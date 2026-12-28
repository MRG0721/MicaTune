// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

namespace MicaTune.Engine.Tests;

internal sealed class FakePlaybackBackend : IPlaybackBackend
{
    public event Action? MediaOpened;

    public event Action? MediaEnded;

    public event Action<string>? MediaFailed;

    public event Action<PlaybackBackendState>? PlaybackStateChanged;

    public event Action<TimeSpan>? PositionChanged;

    public event Action<TimeSpan>? DurationChanged;

    public event Action? NextRequested;

    public event Action? PreviousRequested;

    public List<string> SetSourceCalls { get; } = [];

    public List<TimeSpan> PositionRequests { get; } = [];

    public List<TrackData> MetadataUpdates { get; } = [];

    public List<bool> TransportStatusUpdates { get; } = [];

    public List<TaskCompletionSource> PendingSourceCompletions { get; } = [];

    public Exception? SetSourceException { get; set; }

    public bool HoldSetSource { get; set; }

    public bool TrySetPositionSucceeds { get; set; } = true;

    public string? CurrentSourcePath { get; private set; }

    public PlaybackBackendState PlaybackState { get; private set; }

    public TimeSpan Duration { get; set; }

    public double Volume { get; set; }

    public bool IsMuted { get; set; }

    public int PlayCalls { get; private set; }

    public int PauseCalls { get; private set; }

    public int ClearSourceCalls { get; private set; }

    public int DisposeCalls { get; private set; }

    public Task SetSourceAsync(string filePath)
    {
        SetSourceCalls.Add(filePath);
        CurrentSourcePath = filePath;

        if (SetSourceException is not null)
        {
            return Task.FromException(SetSourceException);
        }

        if (HoldSetSource)
        {
            var completion = new TaskCompletionSource();
            PendingSourceCompletions.Add(completion);
            return completion.Task;
        }

        return Task.CompletedTask;
    }

    public void CompletePendingSource(int index, Exception? exception = null)
    {
        var completion = PendingSourceCompletions[index];
        if (exception is null)
        {
            completion.TrySetResult();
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
    }

    public void RaiseMediaOpened()
    {
        MediaOpened?.Invoke();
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
}
