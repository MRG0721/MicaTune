// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

namespace MicaTune.Engine.Tests;

internal sealed class FakePlaybackBackend : IPlaybackBackend
{
    public event Action<long>? MediaOpened;

    public event Action? MediaEnded;

    public event Action<string>? MediaFailed;

    public event Action<PlaybackBackendState>? PlaybackStateChanged;

    public event Action<TimeSpan>? PositionChanged;

    public event Action<TimeSpan>? DurationChanged;

    public event Action? NextRequested;

    public event Action? PreviousRequested;

    public List<string> SetSourceCalls { get; } = [];

    public List<long> SetSourceVersions { get; } = [];

    public List<TimeSpan> PositionRequests { get; } = [];

    public List<TrackData> MetadataUpdates { get; } = [];

    public List<bool> TransportStatusUpdates { get; } = [];

    public List<TaskCompletionSource<bool>> PendingSourceCompletions { get; } = [];

    public Exception? SetSourceException { get; set; }

    public bool HoldSetSource { get; set; }

    public bool TrySetPositionSucceeds { get; set; } = true;

    public string? CurrentSourcePath { get; private set; }

    public long ActiveSourceVersion { get; private set; }

    public PlaybackBackendState PlaybackState { get; private set; }

    public TimeSpan Duration { get; set; }

    public double Volume { get; set; }

    public bool IsMuted { get; set; }

    public int PlayCalls { get; private set; }

    public int PauseCalls { get; private set; }

    public int ClearSourceCalls { get; private set; }

    public int DisposeCalls { get; private set; }

    private readonly List<PendingSourceRequest> _pendingSourceRequests = [];
    private long _latestSourceVersion;

    public Task<bool> SetSourceAsync(
        string filePath,
        long sourceVersion,
        CancellationToken cancellationToken)
    {
        SetSourceCalls.Add(filePath);
        SetSourceVersions.Add(sourceVersion);
        _latestSourceVersion = sourceVersion;

        if (SetSourceException is not null)
        {
            return Task.FromException<bool>(SetSourceException);
        }

        if (HoldSetSource)
        {
            var completion = new TaskCompletionSource<bool>();
            PendingSourceCompletions.Add(completion);
            _pendingSourceRequests.Add(new PendingSourceRequest(
                filePath,
                sourceVersion,
                cancellationToken));
            return completion.Task;
        }

        return Task.FromResult(TryApplySource(
            filePath,
            sourceVersion,
            cancellationToken));
    }

    public void CompletePendingSource(int index, Exception? exception = null)
    {
        var completion = PendingSourceCompletions[index];
        if (exception is null)
        {
            var request = _pendingSourceRequests[index];
            completion.TrySetResult(TryApplySource(
                request.FilePath,
                request.SourceVersion,
                request.CancellationToken));
        }
        else
        {
            completion.TrySetException(exception);
        }
    }

    public bool TrySetPosition(TimeSpan position)
    {
        PositionRequests.Add(position);
        return TrySetPositionSucceeds;
    }

    public void ClearSource()
    {
        ClearSourceCalls++;
        _latestSourceVersion++;
        ActiveSourceVersion = 0;
        CurrentSourcePath = null;
        PlaybackState = PlaybackBackendState.None;
    }

    public void Play()
    {
        PlayCalls++;
        SetPlaybackState(PlaybackBackendState.Playing);
    }

    public void Pause()
    {
        PauseCalls++;
        SetPlaybackState(PlaybackBackendState.Paused);
    }

    public void UpdateMetadata(TrackData track)
    {
        MetadataUpdates.Add(track);
    }

    public void UpdateTransportStatus(bool isPlaying)
    {
        TransportStatusUpdates.Add(isPlaying);
    }

    public void Dispose()
    {
        DisposeCalls++;
        _latestSourceVersion++;
        ActiveSourceVersion = 0;
    }

    public void RaiseMediaOpened()
    {
        MediaOpened?.Invoke(ActiveSourceVersion);
    }

    public void RaiseMediaOpenedForVersion(long sourceVersion)
    {
        MediaOpened?.Invoke(sourceVersion);
    }

    public void RaiseMediaEnded()
    {
        MediaEnded?.Invoke();
    }

    public void RaiseMediaFailed(string message)
    {
        MediaFailed?.Invoke(message);
    }

    public void RaisePlaybackState(PlaybackBackendState state)
    {
        PlaybackState = state;
        PlaybackStateChanged?.Invoke(state);
    }

    public void RaisePosition(TimeSpan position)
    {
        PositionChanged?.Invoke(position);
    }

    public void RaiseDuration(TimeSpan duration)
    {
        DurationChanged?.Invoke(duration);
    }

    public void RequestNext()
    {
        NextRequested?.Invoke();
    }

    public void RequestPrevious()
    {
        PreviousRequested?.Invoke();
    }

    private void SetPlaybackState(PlaybackBackendState state)
    {
        if (PlaybackState == state)
        {
            return;
        }

        PlaybackState = state;
        PlaybackStateChanged?.Invoke(state);
    }

    private bool TryApplySource(
        string filePath,
        long sourceVersion,
        CancellationToken cancellationToken)
    {
        if (cancellationToken.IsCancellationRequested
            || sourceVersion != _latestSourceVersion)
        {
            return false;
        }

        CurrentSourcePath = filePath;
        ActiveSourceVersion = sourceVersion;
        return true;
    }

    private sealed record PendingSourceRequest(
        string FilePath,
        long SourceVersion,
        CancellationToken CancellationToken);
}
