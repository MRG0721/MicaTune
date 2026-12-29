// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Globalization;
using Microsoft.UI.Dispatching;
using MicaTune.Engine;
using MicaTune.Models;
using MicaTune.Services;

namespace MicaTune.ViewModels;

internal sealed class PlaybackCoordinator : IDisposable
{
    private readonly PlaybackEngine _playbackEngine;
    private readonly PlaybackStateService _playbackStateService;
    private readonly PreferencesService _preferencesService;
    private readonly AppearanceState _appearanceState;
    private double _volumeWheelStepPercent;
    private DateTimeOffset _lastStateSaveAt = DateTimeOffset.MinValue;
    private bool _disposed;

    public PlaybackCoordinator(
        DispatcherQueue dispatcher,
        PlaybackStateService playbackStateService,
        PreferencesService preferencesService,
        AppearanceState appearanceState)
    {
        _playbackStateService = playbackStateService
            ?? throw new ArgumentNullException(nameof(playbackStateService));
        _preferencesService = preferencesService
            ?? throw new ArgumentNullException(nameof(preferencesService));
        _appearanceState = appearanceState
            ?? throw new ArgumentNullException(nameof(appearanceState));

        var playbackState = _playbackStateService.Load();
        var preferences = _preferencesService.Load();
        _volumeWheelStepPercent = NormalizeVolumeWheelStepPercent(
            preferences.VolumeWheelStepPercent);
        _appearanceState.Load(preferences);
        SavedCurrentTrackId = playbackState.CurrentTrackId;
        SavedPosition = TimeSpan.FromSeconds(Math.Max(0, playbackState.PositionSeconds));

        var playbackBackend = new PlaybackService(dispatcher);
        _playbackEngine = new PlaybackEngine(
            playbackBackend,
            Math.Clamp(preferences.Volume, 0, 1),
            preferences.IsMuted,
            preferences.Shuffle,
            preferences.RepeatMode);

        _playbackEngine.StateChanged += OnPlaybackEngineStateChanged;
        _playbackEngine.StateSaveRequested += OnPlaybackEngineStateSaveRequested;
        _playbackEngine.PlayingChanged += OnPlaybackEnginePlayingChanged;
        _playbackEngine.PositionUpdated += OnPlaybackEnginePositionUpdated;
        _playbackEngine.TrackOpened += OnPlaybackEngineTrackOpened;
        _playbackEngine.DurationUpdated += OnPlaybackEngineDurationUpdated;
        _playbackEngine.OpenFailed += OnPlaybackEngineOpenFailed;
        _playbackEngine.PlaybackFailed += OnPlaybackEnginePlaybackFailed;
    }

    public event Action? StateChanged;

    public event Action<TrackData, TimeSpan>? TrackOpened;

    public event Action<TrackData, TimeSpan>? DurationUpdated;

    public event Action<TrackData, Exception>? OpenFailed;

    public event Action<string, TrackData?>? PlaybackFailed;

    public ulong? SavedCurrentTrackId { get; }

    public TimeSpan SavedPosition { get; }

    public TrackData? CurrentTrack => _playbackEngine.CurrentTrack;

    public bool IsPlaying => _playbackEngine.IsPlaying;

    public bool IsBusy => _playbackEngine.IsBusy;

    public bool IsMuted => _playbackEngine.IsMuted;

    public bool Shuffle => _playbackEngine.Shuffle;

    public double Volume => _playbackEngine.Volume;

    public double VolumeWheelStepPercent => _volumeWheelStepPercent;

    public RepeatMode RepeatMode => _playbackEngine.RepeatMode;

    public TimeSpan Position => _playbackEngine.Position;

    public TimeSpan Duration => _playbackEngine.Duration;

    public double ProgressValue => _playbackEngine.ProgressValue;

    public void SetQueue(IReadOnlyList<TrackData> tracks) =>
        _playbackEngine.SetQueue(tracks);

    public void ClearQueue() => _playbackEngine.ClearQueue();

    public Task<PlaybackSelectionResult> SelectTrackAsync(
        TrackData track,
        bool autoplay,
        TimeSpan startAt) =>
        _playbackEngine.SelectTrackAsync(track, autoplay, startAt);

    public Task TogglePlayPauseAsync() => _playbackEngine.TogglePlayPauseAsync();

    public Task PlayAllAsync() => _playbackEngine.PlayAllAsync();

    public Task<bool> NextAsync() => _playbackEngine.NextAsync();

    public Task PreviousAsync() => _playbackEngine.PreviousAsync();

    public void SeekToFraction(double fraction)
    {
        if (!_playbackEngine.SeekToFraction(fraction))
        {
            return;
        }

        if (DateTimeOffset.UtcNow - _lastStateSaveAt >= TimeSpan.FromMilliseconds(350))
        {
            SavePlaybackState();
        }
    }

    public void SeekBy(TimeSpan delta)
    {
        if (_playbackEngine.SeekBy(delta))
        {
            SavePlaybackState();
        }
    }

    public void SetVolume(double value)
    {
        _playbackEngine.SetVolume(value);
        SavePreferences();
    }

    public bool SetVolumeWheelStepPercent(double value)
    {
        var normalized = NormalizeVolumeWheelStepPercent(value);
        if (Math.Abs(_volumeWheelStepPercent - normalized) < 0.000001)
        {
            return false;
        }

        _volumeWheelStepPercent = normalized;
        SavePreferences();
        return true;
    }

    public void ToggleMute()
    {
        _playbackEngine.ToggleMute();
        SavePreferences();
    }

    public void ToggleShuffle()
    {
        _playbackEngine.ToggleShuffle();
        SavePreferences();
    }

    public void CycleRepeatMode()
    {
        _playbackEngine.CycleRepeatMode();
        SavePreferences();
    }

    public void SavePlaybackState()
    {
        if (_disposed)
        {
            return;
        }

        _playbackStateService.Save(new AppPlaybackState
        {
            CurrentTrackId = ParseTrackId(_playbackEngine.CurrentTrack?.Id),
            PositionSeconds = Math.Max(0, _playbackEngine.Position.TotalSeconds)
        });
        _lastStateSaveAt = DateTimeOffset.UtcNow;
    }

    public void SavePreferences()
    {
        if (_disposed)
        {
            return;
        }

        var preferences = new AppPreferences
        {
            RepeatMode = _playbackEngine.RepeatMode,
            Shuffle = _playbackEngine.Shuffle,
            Volume = _playbackEngine.Volume,
            IsMuted = _playbackEngine.IsMuted,
            VolumeWheelStepPercent = _volumeWheelStepPercent
        };
        _appearanceState.ApplyTo(preferences);
        _preferencesService.Save(preferences);
    }

    public void SaveState()
    {
        SavePlaybackState();
        SavePreferences();
    }

    public void Dispose()
    {
        if (_disposed)
        {
            return;
        }

        SaveState();
        _disposed = true;
        _playbackEngine.Dispose();
    }

    private static double NormalizeVolumeWheelStepPercent(double value)
    {
        if (double.IsNaN(value) || double.IsInfinity(value))
        {
            return AppPreferences.DefaultVolumeWheelStepPercent;
        }

        return Math.Clamp(
            value,
            AppPreferences.MinimumVolumeWheelStepPercent,
            AppPreferences.MaximumVolumeWheelStepPercent);
    }

    private static ulong? ParseTrackId(string? trackId)
    {
        return ulong.TryParse(
            trackId,
            NumberStyles.None,
            CultureInfo.InvariantCulture,
            out var parsedTrackId)
            ? parsedTrackId
            : null;
    }

    private void OnPlaybackEngineStateChanged()
    {
        if (!_disposed)
        {
            StateChanged?.Invoke();
        }
    }

    private void OnPlaybackEngineStateSaveRequested()
    {
        if (!_disposed)
        {
            SavePlaybackState();
        }
    }

    private void OnPlaybackEnginePlayingChanged(bool isPlaying)
    {
        if (!_disposed && !isPlaying)
        {
            SavePlaybackState();
        }
    }

    private void OnPlaybackEnginePositionUpdated(TimeSpan position)
    {
        if (!_disposed
            && DateTimeOffset.UtcNow - _lastStateSaveAt >= TimeSpan.FromSeconds(5))
        {
            SavePlaybackState();
        }
    }

    private void OnPlaybackEngineTrackOpened(
        TrackData data,
        TimeSpan duration)
    {
        if (!_disposed)
        {
            TrackOpened?.Invoke(data, duration);
        }
    }

    private void OnPlaybackEngineDurationUpdated(
        TrackData data,
        TimeSpan duration)
    {
        if (!_disposed)
        {
            DurationUpdated?.Invoke(data, duration);
        }
    }

    private void OnPlaybackEngineOpenFailed(
        TrackData track,
        Exception exception)
    {
        if (!_disposed)
        {
            OpenFailed?.Invoke(track, exception);
        }
    }

    private void OnPlaybackEnginePlaybackFailed(
        string message,
        TrackData? track)
    {
        if (!_disposed)
        {
            PlaybackFailed?.Invoke(message, track);
        }
    }
}
