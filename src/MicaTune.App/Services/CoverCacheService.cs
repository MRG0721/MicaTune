// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using Windows.Storage.FileProperties;

namespace MicaTune.Services;

public sealed class CoverCacheService
{
    private readonly string _coversDirectory;

    public CoverCacheService()
        : this(AppPaths.CoversDirectory)
    {
    }

    internal CoverCacheService(string coversDirectory)
    {
        _coversDirectory = coversDirectory;
    }

    public bool TryGetExistingPath(string trackId, out string path)
    {
        path = string.Empty;
        if (!TryResolveCachePath(trackId, out var candidate))
        {
            return false;
        }

        try
        {
            if (!File.Exists(candidate) || new FileInfo(candidate).Length == 0)
            {
                return false;
            }

            path = candidate;
            return true;
        }
        catch (Exception exception)
        {
            AppLog.Error($"Unable to inspect cover cache for track {trackId}.", exception);
            return false;
        }
    }

    public async Task SaveThumbnailAsync(
        string trackId,
        StorageItemThumbnail thumbnail,
        CancellationToken cancellationToken)
    {
        if (!TryResolveCachePath(trackId, out var targetPath))
        {
            return;
        }

        var temporaryPath = targetPath + ".tmp";
        try
        {
            Directory.CreateDirectory(_coversDirectory);
            thumbnail.Seek(0);
            using (var source = thumbnail.AsStreamForRead())
            using (var destination = new FileStream(
                temporaryPath,
                FileMode.Create,
                FileAccess.Write,
                FileShare.None,
                81920,
                FileOptions.Asynchronous | FileOptions.SequentialScan))
            {
                await source.CopyToAsync(destination, 81920, cancellationToken);
                await destination.FlushAsync(cancellationToken);
            }

            cancellationToken.ThrowIfCancellationRequested();
            File.Move(temporaryPath, targetPath, true);
        }
        catch (OperationCanceledException)
        {
        }
        catch (Exception exception)
        {
            AppLog.Error($"Unable to persist cover cache for track {trackId}.", exception);
        }
        finally
        {
            TryDeleteFile(temporaryPath);
        }
    }

    public bool Delete(string trackId)
    {
        if (!TryResolveCachePath(trackId, out var path))
        {
            return false;
        }

        try
        {
            if (File.Exists(path))
            {
                File.Delete(path);
            }

            return true;
        }
        catch (Exception exception)
        {
            AppLog.Error($"Unable to delete cover cache for track {trackId}.", exception);
            return false;
        }
    }

    private bool TryResolveCachePath(string trackId, out string path)
    {
        path = string.Empty;
        if (string.IsNullOrWhiteSpace(trackId))
        {
            return false;
        }

        try
        {
            var root = Path.TrimEndingDirectorySeparator(_coversDirectory);
            var candidate = Path.GetFullPath(Path.Combine(root, trackId));
            var rootPrefix = root + Path.DirectorySeparatorChar;
            if (!candidate.StartsWith(rootPrefix, StringComparison.OrdinalIgnoreCase))
            {
                return false;
            }

            path = candidate;
            return true;
        }
        catch
        {
            return false;
        }
    }

    private static void TryDeleteFile(string path)
    {
        try
        {
            if (File.Exists(path))
            {
                File.Delete(path);
            }
        }
        catch
        {
        }
    }
}
