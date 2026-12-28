// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Globalization;
using MicaTune.Engine;
using MicaTune.Models;

namespace MicaTune.Services;

public sealed class LibraryService
{
    public static readonly string[] SupportedExtensions =
    [
        ".mp3",
        ".flac",
        ".wav",
        ".m4a",
        ".aac"
    ];

    private static readonly HashSet<string> _supportedExtensionSet =
        new(SupportedExtensions, StringComparer.OrdinalIgnoreCase);

    private readonly string _statePath;
    private readonly CoverCacheService? _coverCacheService;
    private LibraryState _state = new();
    private bool _isRestored;

    public LibraryService(CoverCacheService coverCacheService)
        : this(AppPaths.LibraryPath, coverCacheService)
    {
    }

    internal LibraryService(
        string statePath,
        CoverCacheService? coverCacheService = null)
    {
        _statePath = statePath;
        _coverCacheService = coverCacheService;
        if (!File.Exists(_statePath))
        {
            SaveState();
        }
    }

    public IReadOnlyList<TrackData> Restore()
    {
        _isRestored = true;
        var cfgExisted = File.Exists(_statePath);
        _state = LoadState();
        var changed = !cfgExisted;
        var validRoots = new List<LibraryRoot>();

        foreach (var root in _state.Roots)
        {
            try
            {
                var fullPath = Path.TrimEndingDirectorySeparator(Path.GetFullPath(root.Path));
                if (!Directory.Exists(fullPath))
                {
                    changed = true;
                    continue;
                }

                root.Path = fullPath;
                validRoots.Add(root);
            }
            catch
            {
                changed = true;
            }
        }

        _state.Roots = validRoots;
        var rootsById = _state.Roots.ToDictionary(root => root.Id);
        var validTracks = new List<TrackEntry>();

        foreach (var track in _state.Tracks)
        {
            if (rootsById.TryGetValue(track.RootId, out var root)
                && TryResolveTrackPath(root, track.RelativePath, out var fullPath)
                && File.Exists(fullPath)
                && IsSupportedFile(fullPath))
            {
                validTracks.Add(track);
            }
            else
            {
                DeleteCoverCache(track);
                changed = true;
            }
        }

        _state.Tracks = validTracks;
        NormalizeTrackPositions();

        var usedRootIds = validTracks
            .Select(track => track.RootId)
            .ToHashSet();
        var rootCount = _state.Roots.Count;
        _state.Roots.RemoveAll(root => !usedRootIds.Contains(root.Id));
        changed |= rootCount != _state.Roots.Count;

        if (changed)
        {
            SaveState();
        }

        return BuildData();
    }

    public static IReadOnlyList<string> ScanFolder(string folderPath)
    {
        var fullPath = Path.GetFullPath(folderPath);
        if (!Directory.Exists(fullPath))
        {
            return [];
        }

        var options = new EnumerationOptions
        {
            RecurseSubdirectories = true,
            IgnoreInaccessible = true,
            ReturnSpecialDirectories = false,
            AttributesToSkip = FileAttributes.ReparsePoint | FileAttributes.System
        };

        return Directory
            .EnumerateFiles(fullPath, "*", options)
            .Where(IsSupportedFile)
            .OrderBy(path => path, StringComparer.OrdinalIgnoreCase)
            .ToArray();
    }

    public IReadOnlyList<TrackData> AddFiles(IEnumerable<string> filePaths)
    {
        EnsureRestored();
        var addedTracks = new List<TrackEntry>();
        var changed = false;
        var candidateFiles = GetExistingSupportedFiles(filePaths)
            .OrderBy(
                Path.GetFileName,
                StringComparer.OrdinalIgnoreCase)
            .ThenBy(path => path, StringComparer.OrdinalIgnoreCase)
            .ToArray();
        var rootIdAllocator = new IdAllocator(
            _state.Roots.Select(root => root.Id));
        var trackIdAllocator = new IdAllocator(
            _state.Tracks.Select(track => track.Id));

        foreach (var fullPath in candidateFiles)
        {
            var directory = Path.GetDirectoryName(fullPath);
            if (string.IsNullOrWhiteSpace(directory))
            {
                continue;
            }

            var root = GetOrCreateRoot(directory, rootIdAllocator);
            changed |= AddTrackUnderRoot(
                root,
                fullPath,
                addedTracks,
                trackIdAllocator);
        }

        if (changed)
        {
            SaveState();
        }

        return BuildDataFor(addedTracks).ToArray();
    }

    public IReadOnlyList<TrackData> AddScannedFolder(
        string folderPath,
        IReadOnlyList<string> files)
    {
        EnsureRestored();
        var fullFolderPath = Path.TrimEndingDirectorySeparator(Path.GetFullPath(folderPath));
        if (!Directory.Exists(fullFolderPath))
        {
            return [];
        }

        var candidateFiles = GetExistingSupportedFiles(files)
            .OrderBy(path => path, StringComparer.OrdinalIgnoreCase)
            .ToArray();
        var rootIdAllocator = new IdAllocator(
            _state.Roots.Select(root => root.Id));
        var trackIdAllocator = new IdAllocator(
            _state.Tracks.Select(track => track.Id));
        var root = GetOrCreateRoot(fullFolderPath, rootIdAllocator);
        var addedTracks = new List<TrackEntry>();
        var changed = false;

        foreach (var fullPath in candidateFiles)
        {
            changed |= AddTrackUnderRoot(
                root,
                fullPath,
                addedTracks,
                trackIdAllocator);
        }

        if (changed)
        {
            SaveState();
        }

        return BuildDataFor(addedTracks).ToArray();
    }

    public bool RemoveTrack(string trackId)
    {
        EnsureRestored();
        if (!TryParseTrackId(trackId, out var parsedTrackId))
        {
            return false;
        }

        var track = _state.Tracks.FirstOrDefault(item => item.Id == parsedTrackId);
        if (track is null)
        {
            return false;
        }

        _state.Tracks.Remove(track);
        NormalizeTrackPositions();
        if (!_state.Tracks.Any(item => item.RootId == track.RootId))
        {
            _state.Roots.RemoveAll(root => root.Id == track.RootId);
        }

        DeleteCoverCache(track);
        SaveState();
        return true;
    }

    public void ClearTracks()
    {
        EnsureRestored();
        foreach (var track in _state.Tracks)
        {
            DeleteCoverCache(track);
        }

        _state = new LibraryState();
        _isRestored = true;
        SaveState();
    }

    private void EnsureRestored()
    {
        if (!_isRestored)
        {
            Restore();
        }
    }

    private bool AddTrackUnderRoot(
        LibraryRoot root,
        string fullPath,
        ICollection<TrackEntry> addedTracks,
        IdAllocator trackIdAllocator)
    {
        if (!File.Exists(fullPath) || !IsSupportedFile(fullPath))
        {
            return false;
        }

        var normalizedPath = Path.GetFullPath(fullPath);
        if (!TryGetRelativePath(root.Path, normalizedPath, out var relativePath))
        {
            return false;
        }

        var existing = _state.Tracks.FirstOrDefault(track =>
            track.RootId == root.Id
            && string.Equals(track.RelativePath, relativePath, StringComparison.OrdinalIgnoreCase));

        if (existing is not null)
        {
            return false;
        }

        var entry = new TrackEntry
        {
            Id = trackIdAllocator.Next(),
            RootId = root.Id,
            Position = _state.Tracks.Count,
            RelativePath = relativePath,
            Title = Path.GetFileNameWithoutExtension(normalizedPath)
        };

        _state.Tracks.Add(entry);
        addedTracks.Add(entry);
        return true;
    }

    private LibraryRoot GetOrCreateRoot(
        string directory,
        IdAllocator rootIdAllocator)
    {
        var fullPath = Path.TrimEndingDirectorySeparator(Path.GetFullPath(directory));
        var existing = _state.Roots.FirstOrDefault(root =>
            string.Equals(root.Path, fullPath, StringComparison.OrdinalIgnoreCase));
        if (existing is not null)
        {
            return existing;
        }

        var root = new LibraryRoot
        {
            Id = rootIdAllocator.Next(),
            Path = fullPath
        };

        _state.Roots.Add(root);
        return root;
    }

    private IReadOnlyList<TrackData> BuildData()
    {
        return BuildDataFor(_state.Tracks);
    }

    private IReadOnlyList<TrackData> BuildDataFor(IEnumerable<TrackEntry> tracks)
    {
        var rootsById = _state.Roots.ToDictionary(root => root.Id);
        var result = new List<TrackData>();

        foreach (var track in tracks)
        {
            if (!rootsById.TryGetValue(track.RootId, out var root)
                || !TryResolveTrackPath(root, track.RelativePath, out var fullPath))
            {
                continue;
            }

            var fileName = Path.GetFileName(track.RelativePath);
            var extension = Path.GetExtension(track.RelativePath).TrimStart('.').ToUpperInvariant();
            result.Add(new TrackData(
                FormatId(track.Id),
                FormatId(root.Id),
                track.RelativePath,
                fullPath,
                track.Title,
                fileName,
                extension));
        }

        return result;
    }

    private static bool TryResolveTrackPath(
        LibraryRoot root,
        string relativePath,
        out string fullPath)
    {
        fullPath = string.Empty;
        try
        {
            var candidate = Path.GetFullPath(Path.Combine(root.Path, relativePath));
            var rootPrefix = Path.TrimEndingDirectorySeparator(root.Path)
                + Path.DirectorySeparatorChar;
            if (!candidate.StartsWith(rootPrefix, StringComparison.OrdinalIgnoreCase))
            {
                return false;
            }

            fullPath = candidate;
            return true;
        }
        catch
        {
            return false;
        }
    }

    private static bool TryGetRelativePath(
        string rootPath,
        string fullPath,
        out string relativePath)
    {
        relativePath = string.Empty;
        var rootPrefix = Path.TrimEndingDirectorySeparator(rootPath)
            + Path.DirectorySeparatorChar;
        if (!fullPath.StartsWith(rootPrefix, StringComparison.OrdinalIgnoreCase))
        {
            return false;
        }

        relativePath = Path.GetRelativePath(rootPath, fullPath);
        return !relativePath.StartsWith("..", StringComparison.Ordinal)
            && !Path.IsPathRooted(relativePath);
    }

    private static bool IsSupportedFile(string path) =>
        _supportedExtensionSet.Contains(Path.GetExtension(path));

    private static IEnumerable<string> GetExistingSupportedFiles(
        IEnumerable<string> filePaths)
    {
        foreach (var filePath in filePaths)
        {
            string fullPath;
            try
            {
                fullPath = Path.GetFullPath(filePath);
            }
            catch
            {
                continue;
            }

            if (File.Exists(fullPath) && IsSupportedFile(fullPath))
            {
                yield return fullPath;
            }
        }
    }

    private void NormalizeTrackPositions()
    {
        for (var index = 0; index < _state.Tracks.Count; index++)
        {
            _state.Tracks[index].Position = index;
        }
    }

    private static string FormatId(ulong id) =>
        id.ToString(CultureInfo.InvariantCulture);

    private static bool TryParseTrackId(string value, out ulong trackId)
    {
        return ulong.TryParse(
            value,
            NumberStyles.None,
            CultureInfo.InvariantCulture,
            out trackId);
    }

    private void DeleteCoverCache(TrackEntry track)
    {
        _coverCacheService?.Delete(FormatId(track.Id));
    }

    private LibraryState LoadState()
    {
        if (File.Exists(_statePath))
        {
            if (!ConfigFileTransaction.TryReadDocument(
                _statePath,
                out var document,
                out _,
                out var readError))
            {
                LogFailure("Failed to read library state.", readError);
                return new LibraryState();
            }

            if (!LibraryConfigMapper.TryMap(
                document,
                out var mappedState,
                out var mapError))
            {
                LogFailure("Failed to map library state.", mapError);
                return new LibraryState();
            }

            return mappedState;
        }

        return new LibraryState();
    }

    private void SaveState()
    {
        try
        {
            var directory = Path.GetDirectoryName(_statePath);
            if (!string.IsNullOrWhiteSpace(directory))
            {
                Directory.CreateDirectory(directory);
            }

            if (!LibraryConfigMapper.TryToDocument(
                    _state,
                    out var document,
                    out var validationError))
            {
                LogFailure(
                    "Failed to validate library state before save.",
                    validationError);
                return;
            }

            if (!ConfigFileTransaction.TryWriteDocument(
                _statePath,
                document,
                out var error))
            {
                LogFailure("Failed to save library state.", error);
            }
        }
        catch (Exception exception)
        {
            AppLog.Error("Failed to save library state.", exception);
        }
    }

    private static void LogFailure(string message, string error)
    {
        AppLog.Error(message, new InvalidOperationException(error));
    }

    private sealed class IdAllocator
    {
        private readonly HashSet<ulong> _usedIds;
        private ulong _candidate;
        private bool _exhausted;

        public IdAllocator(IEnumerable<ulong> existingIds)
        {
            _usedIds = existingIds.ToHashSet();
            (_candidate, _exhausted) = FindFirstFree(_usedIds);
        }

        public ulong Next()
        {
            if (_exhausted)
            {
                throw new InvalidOperationException(
                    "No free unsigned 64-bit IDs remain.");
            }

            var allocated = _candidate;
            _usedIds.Add(allocated);
            if (allocated == ulong.MaxValue)
            {
                _exhausted = true;
                return allocated;
            }

            _candidate = allocated + 1;
            while (_usedIds.Contains(_candidate))
            {
                if (_candidate == ulong.MaxValue)
                {
                    _exhausted = true;
                    break;
                }

                _candidate++;
            }

            return allocated;
        }

        private static (ulong Candidate, bool Exhausted) FindFirstFree(
            HashSet<ulong> usedIds)
        {
            ulong candidate = 0;
            foreach (var id in usedIds.OrderBy(value => value))
            {
                if (id > candidate)
                {
                    return (candidate, false);
                }

                if (id == candidate)
                {
                    if (candidate == ulong.MaxValue)
                    {
                        return (candidate, true);
                    }

                    candidate++;
                }
            }

            return (candidate, false);
        }
    }
}
