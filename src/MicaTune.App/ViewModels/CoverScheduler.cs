// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using Microsoft.UI.Xaml.Media.Imaging;
using MicaTune.Models;
using MicaTune.Services;
using Windows.Storage;
using Windows.Storage.FileProperties;

namespace MicaTune.ViewModels;

internal sealed class CoverScheduler : IDisposable
{
    private const uint CoverDecodeWidth = 384;

    private readonly CoverCacheService _coverCacheService;
    private readonly Func<TrackItem, bool> _isTrackActive;
    private readonly HashSet<TrackItem> _coverLoads = [];
    private readonly Dictionary<TrackItem, CancellationTokenSource> _coverTrackCancellations = [];
    private readonly SemaphoreSlim _coverGate = new(3, 3);
    private readonly CancellationTokenSource _coverCancellation = new();
    private bool _disposed;

    public CoverScheduler(
        CoverCacheService coverCacheService,
        Func<TrackItem, bool> isTrackActive)
    {
        _coverCacheService = coverCacheService
            ?? throw new ArgumentNullException(nameof(coverCacheService));
        _isTrackActive = isTrackActive
            ?? throw new ArgumentNullException(nameof(isTrackActive));
    }

    public event Action<TrackItem>? CoverLoaded;

    public void QueueLoads(
        IEnumerable<TrackItem> tracks,
        TrackItem? priorityTrack = null,
        bool allowShellFallback = true)
    {
        if (priorityTrack is not null)
        {
            EnsureLoad(priorityTrack, allowShellFallback);
        }

        foreach (var track in tracks)
        {
            if (!ReferenceEquals(track, priorityTrack))
            {
                EnsureLoad(track, allowShellFallback);
            }
        }
    }

    public void EnsureLoad(
        TrackItem track,
        bool allowShellFallback = true)
    {
        _ = EnsureCoverAsync(track, allowShellFallback);
    }

    public void Cancel(TrackItem track)
    {
        if (_coverTrackCancellations.TryGetValue(track, out var cancellation))
        {
            CancelSafely(cancellation);
        }
    }

    public void CancelAll()
    {
        foreach (var cancellation in _coverTrackCancellations.Values.ToArray())
        {
            CancelSafely(cancellation);
        }
    }

    public void Dispose()
    {
        if (_disposed)
        {
            return;
        }

        _disposed = true;
        _coverCancellation.Cancel();
    }

    private async Task EnsureCoverAsync(
        TrackItem track,
        bool allowShellFallback = true)
    {
        if (_disposed
            || track.HasCover
            || !_coverLoads.Add(track))
        {
            return;
        }

        using var trackCancellation = new CancellationTokenSource();
        _coverTrackCancellations[track] = trackCancellation;
        using var linkedCancellation = CancellationTokenSource.CreateLinkedTokenSource(
            _coverCancellation.Token,
            trackCancellation.Token);
        var cancellationToken = linkedCancellation.Token;
        try
        {
            await _coverGate.WaitAsync(cancellationToken);
            try
            {
                if (CanLoadCover(track, cancellationToken))
                {
                    await LoadCoverInsideGateAsync(
                        track,
                        allowShellFallback,
                        cancellationToken);
                }
            }
            finally
            {
                _coverGate.Release();
            }
        }
        catch (OperationCanceledException)
        {
        }
        catch (Exception exception)
        {
            AppLog.Error($"Unable to load cover for {track.FileName}.", exception);
        }
        finally
        {
            _coverLoads.Remove(track);
            if (_coverTrackCancellations.TryGetValue(
                    track,
                    out var registeredCancellation)
                && ReferenceEquals(registeredCancellation, trackCancellation))
            {
                _coverTrackCancellations.Remove(track);
            }
        }
    }

    private async Task LoadCoverInsideGateAsync(
        TrackItem track,
        bool allowShellFallback,
        CancellationToken cancellationToken)
    {
        var cachedCover = await TryLoadCachedCoverAsync(
            track,
            cancellationToken);
        if (cachedCover is not null)
        {
            if (CanLoadCover(track, cancellationToken))
            {
                PublishCover(
                    track,
                    cachedCover,
                    $"Loaded cached cover for {track.FileName}.");
            }

            return;
        }

        if (allowShellFallback)
        {
            await LoadShellCoverAsync(track, cancellationToken);
        }
    }

    private async Task LoadShellCoverAsync(
        TrackItem track,
        CancellationToken cancellationToken)
    {
        var file = await StorageFile.GetFileFromPathAsync(track.FilePath);
        var thumbnail = await file.GetThumbnailAsync(
            ThumbnailMode.MusicView,
            CoverDecodeWidth,
            ThumbnailOptions.ResizeThumbnail);

        if (thumbnail is null
            || thumbnail.Type != ThumbnailType.Image
            || thumbnail.Size == 0)
        {
            return;
        }

        using (thumbnail)
        {
            thumbnail.Seek(0);
            var bitmap = new BitmapImage
            {
                DecodePixelWidth = (int)CoverDecodeWidth
            };
            await bitmap.SetSourceAsync(thumbnail);

            if (!CanLoadCover(track, cancellationToken))
            {
                return;
            }

            await _coverCacheService.SaveThumbnailAsync(
                track.Id,
                thumbnail,
                cancellationToken);
            cancellationToken.ThrowIfCancellationRequested();
            PublishCover(
                track,
                bitmap,
                $"Loaded cover for {track.FileName}.");
        }
    }

    private void PublishCover(
        TrackItem track,
        BitmapImage cover,
        string logMessage)
    {
        track.SetCover(cover);
        AppLog.Info(logMessage);
        CoverLoaded?.Invoke(track);
    }

    private bool CanLoadCover(
        TrackItem track,
        CancellationToken cancellationToken)
    {
        return !_disposed
            && !cancellationToken.IsCancellationRequested
            && !track.HasCover
            && _isTrackActive(track);
    }

    private async Task<BitmapImage?> TryLoadCachedCoverAsync(
        TrackItem track,
        CancellationToken cancellationToken)
    {
        if (!_coverCacheService.TryGetExistingPath(track.Id, out var cachePath))
        {
            return null;
        }

        try
        {
            cancellationToken.ThrowIfCancellationRequested();
            var file = await StorageFile.GetFileFromPathAsync(cachePath);
            using var stream = await file.OpenReadAsync();
            cancellationToken.ThrowIfCancellationRequested();
            var bitmap = new BitmapImage
            {
                DecodePixelWidth = (int)CoverDecodeWidth
            };
            await bitmap.SetSourceAsync(stream);
            return bitmap;
        }
        catch (OperationCanceledException)
        {
            throw;
        }
        catch (Exception exception)
        {
            AppLog.Error($"Unable to load cached cover for {track.FileName}.", exception);
            return null;
        }
    }

    private static void CancelSafely(CancellationTokenSource cancellation)
    {
        try
        {
            cancellation.Cancel();
        }
        catch (ObjectDisposedException)
        {
        }
    }
}
