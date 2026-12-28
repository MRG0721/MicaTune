// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using MPlayer.Engine;
using MPlayer.Models;

namespace MPlayer.Services;

public sealed class LibraryService
{
    public static readonly string[] SupportedExtensions =
    [
        ".mp3",
        ".flac",
        ".wav",
        ".m4a",
        ".aac",
        ".ogg",
        ".opus"
    ];

    private static readonly HashSet<string> _supportedExtensionSet =
        new(SupportedExtensions, StringComparer.OrdinalIgnoreCase);

    private static readonly JsonSerializerOptions _legacyJsonOptions =
        new(JsonSerializerDefaults.Web)
    {
        WriteIndented = true
    };

    private readonly string _statePath;
    private readonly string _legacyJsonPath;
    private LibraryState _state = new();

    public LibraryService()
        : this(AppPaths.LibraryPath, AppPaths.LegacyLibraryPath)
    {
    }

    internal LibraryService(string statePath, string legacyJsonPath)
    {
        _statePath = statePath;
        _legacyJsonPath = legacyJsonPath;
        if (!File.Exists(_statePath) && !File.Exists(_legacyJsonPath))
        {
            SaveState();
        }
    }

    public IReadOnlyList<TrackData> Restore()
    {
        var cfgExisted = File.Exists(_statePath);
        var legacyJsonExisted = File.Exists(_legacyJsonPath);
        var (loadedState, migrationNeeded) = LoadState();
        _state = loadedState;
        var changed = !cfgExisted && !legacyJsonExisted;
        changed |= migrationNeeded;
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
        var rootsById = _state.Roots.ToDictionary(root => root.Id, StringComparer.Ordinal);
        var validTracks = new List<TrackEntry>();

        foreach (var track in _state.Tracks)
        {
            if (rootsById.TryGetValue(track.RootId, out var root)
                && TryResolveTrackPath(root, track.RelativePath, out var fullPath)
                && File.Exists(fullPath))
            {
                validTracks.Add(track);
            }
            else
            {
                changed = true;
            }
        }

        _state.Tracks = validTracks;

        var usedRootIds = validTracks
            .Select(track => track.RootId)
            .ToHashSet(StringComparer.Ordinal);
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
        var addedTracks = new List<TrackEntry>();
        var changed = false;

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

            if (!File.Exists(fullPath) || !IsSupportedFile(fullPath))
            {
                continue;
            }

            var directory = Path.GetDirectoryName(fullPath);
            if (string.IsNullOrWhiteSpace(directory))
            {
                continue;
            }

            var root = GetOrCreateRoot(directory);
            changed |= AddTrackUnderRoot(root, fullPath, addedTracks);
        }

        if (changed)
        {
            SaveState();
        }

        return BuildDataFor(addedTracks)
            .OrderBy(track => track.FileName, StringComparer.OrdinalIgnoreCase)
            .ToArray();
    }

    public IReadOnlyList<TrackData> AddScannedFolder(
        string folderPath,
        IReadOnlyList<string> files)
    {
        var fullFolderPath = Path.TrimEndingDirectorySeparator(Path.GetFullPath(folderPath));
        if (!Directory.Exists(fullFolderPath))
        {
            return [];
        }

        var root = GetOrCreateRoot(fullFolderPath);
        var addedTracks = new List<TrackEntry>();
        var changed = false;

        foreach (var filePath in files)
        {
            changed |= AddTrackUnderRoot(root, filePath, addedTracks);
        }

        if (changed)
        {
            SaveState();
        }

        return BuildDataFor(addedTracks)
            .OrderBy(track => track.RelativePath, StringComparer.OrdinalIgnoreCase)
            .ToArray();
    }

    public bool RemoveTrack(string trackId)
    {
        var track = _state.Tracks.FirstOrDefault(item =>
            string.Equals(item.Id, trackId, StringComparison.Ordinal));
        if (track is null)
        {
            return false;
        }

        _state.Tracks.Remove(track);
        if (!_state.Tracks.Any(item =>
                string.Equals(item.RootId, track.RootId, StringComparison.Ordinal)))
        {
            _state.Roots.RemoveAll(root =>
                string.Equals(root.Id, track.RootId, StringComparison.Ordinal));
        }

        SaveState();
        return true;
    }

    public void ClearTracks()
    {
        _state = new LibraryState();
        SaveState();
    }

    private bool AddTrackUnderRoot(
        LibraryRoot root,
        string fullPath,
        ICollection<TrackEntry> addedTracks)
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
            string.Equals(track.RootId, root.Id, StringComparison.Ordinal)
            && string.Equals(track.RelativePath, relativePath, StringComparison.OrdinalIgnoreCase));

        if (existing is not null)
        {
            return false;
        }

        var entry = new TrackEntry
        {
            Id = BuildTrackId(root.Id, relativePath),
            RootId = root.Id,
            RelativePath = relativePath,
            Title = Path.GetFileNameWithoutExtension(normalizedPath)
        };

        _state.Tracks.Add(entry);
        addedTracks.Add(entry);
        return true;
    }

    private LibraryRoot GetOrCreateRoot(string directory)
    {
        var fullPath = Path.TrimEndingDirectorySeparator(Path.GetFullPath(directory));
        var existing = _state.Roots.FirstOrDefault(root =>
            string.Equals(root.Path, fullPath, StringComparison.OrdinalIgnoreCase));
        if (existing is not null)
        {
            return existing;
        }

        string id;
        do
        {
            id = Convert.ToHexString(RandomNumberGenerator.GetBytes(4)).ToLowerInvariant();
        }
        while (_state.Roots.Any(root => string.Equals(root.Id, id, StringComparison.Ordinal)));

        var root = new LibraryRoot
        {
            Id = id,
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
        var rootsById = _state.Roots.ToDictionary(root => root.Id, StringComparer.Ordinal);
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
                track.Id,
                root.Id,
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

    private static string BuildTrackId(string rootId, string relativePath)
    {
        var normalized = $"{rootId}|{relativePath.Replace('\\', '/')}".ToLowerInvariant();
        var hash = SHA256.HashData(Encoding.UTF8.GetBytes(normalized));
        return Convert.ToHexString(hash.AsSpan(0, 8)).ToLowerInvariant();
    }

    private (LibraryState State, bool MigrationNeeded) LoadState()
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
                return (new LibraryState(), false);
            }

            if (!LibraryConfigMapper.TryMap(
                document,
                out var mappedState,
                out var mapError))
            {
                LogFailure("Failed to map library state.", mapError);
                return (new LibraryState(), false);
            }

            return (mappedState, false);
        }

        if (!File.Exists(_legacyJsonPath))
        {
            return (new LibraryState(), false);
        }

        try
        {
            var json = File.ReadAllText(_legacyJsonPath);
            var legacyState = JsonSerializer.Deserialize<LibraryState>(
                json,
                _legacyJsonOptions);
            if (legacyState is null)
            {
                return (new LibraryState(), false);
            }

            legacyState.Roots ??= [];
            legacyState.Tracks ??= [];
            var migrationDocument = LibraryConfigMapper.ToDocument(legacyState);
            if (!LibraryConfigMapper.TryMap(
                migrationDocument,
                out var normalizedState,
                out var mapError))
            {
                LogFailure(
                    "Failed to validate legacy library state.",
                    mapError);
                return (new LibraryState(), false);
            }

            return (normalizedState, true);
        }
        catch (Exception exception)
        {
            AppLog.Error("Failed to read legacy library state.", exception);
            return (new LibraryState(), false);
        }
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

            var document = LibraryConfigMapper.ToDocument(_state);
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
}
