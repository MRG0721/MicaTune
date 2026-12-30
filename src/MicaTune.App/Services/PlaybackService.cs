// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using Microsoft.UI.Dispatching;
using MicaTune.Engine;
using Windows.Media;
using Windows.Media.Core;
using Windows.Media.Playback;
using Windows.Storage;

namespace MicaTune.Services;

public sealed class PlaybackService : IPlaybackBackend
{
    private readonly DispatcherQueue _dispatcher;
    private readonly object _sourceGate = new();
    private readonly MediaPlayer _player;
    private long _activeSourceVersion;
    private long _latestSourceVersion;
    private bool _disposed;

    public PlaybackService(DispatcherQueue dispatcher)
    {
        _dispatcher = dispatcher;
        _player = new MediaPlayer
        {
            AutoPlay = false
        };

        _player.MediaOpened += (_, _) =>
        {
            var sourceVersion = Volatile.Read(ref _activeSourceVersion);
            AppLog.Info($"Media opened. Duration={_player.PlaybackSession.NaturalDuration}.");
            Dispatch(() => MediaOpened?.Invoke(sourceVersion));
        };
        _player.MediaEnded += (_, _) =>
        {
            AppLog.Info("Media ended.");
            Dispatch(() => MediaEnded?.Invoke());
        };
        _player.MediaFailed += (_, args) =>
        {
            var message = string.IsNullOrWhiteSpace(args.ErrorMessage)
                ? args.Error.ToString()
                : args.ErrorMessage;
            AppLog.Info($"Media failed. Error={message}");
            Dispatch(() => MediaFailed?.Invoke(message));
        };
        _player.PlaybackSession.PlaybackStateChanged += (_, _) =>
        {
            var state = MapState(_player.PlaybackSession.PlaybackState);
            Dispatch(() => PlaybackStateChanged?.Invoke(state));
        };
        _player.PlaybackSession.PositionChanged += (_, _) =>
        {
            var position = _player.PlaybackSession.Position;
            Dispatch(() => PositionChanged?.Invoke(position));
        };
        _player.PlaybackSession.NaturalDurationChanged += (_, _) =>
        {
            var duration = _player.PlaybackSession.NaturalDuration;
            Dispatch(() => DurationChanged?.Invoke(duration));
        };

        _player.CommandManager.NextReceived += (_, args) =>
        {
            args.Handled = true;
            Dispatch(() => NextRequested?.Invoke());
        };
        _player.CommandManager.PreviousReceived += (_, args) =>
        {
            args.Handled = true;
            Dispatch(() => PreviousRequested?.Invoke());
        };
    }

    public event Action<long>? MediaOpened;

    public event Action? MediaEnded;

    public event Action<string>? MediaFailed;

    public event Action<PlaybackBackendState>? PlaybackStateChanged;

    public event Action<TimeSpan>? PositionChanged;

    public event Action<TimeSpan>? DurationChanged;

    public event Action? NextRequested;

    public event Action? PreviousRequested;

    public PlaybackBackendState PlaybackState =>
        MapState(_player.PlaybackSession.PlaybackState);

    public TimeSpan Duration => _player.PlaybackSession.NaturalDuration;

    public double Volume
    {
        get => _player.Volume;
        set => _player.Volume = Math.Clamp(value, 0, 1);
    }

    public bool IsMuted
    {
        get => _player.IsMuted;
        set => _player.IsMuted = value;
    }

    public async Task<bool> SetSourceAsync(
        string filePath,
        long sourceVersion,
        CancellationToken cancellationToken)
    {
        lock (_sourceGate)
        {
            _latestSourceVersion = sourceVersion;
        }

        var file = await StorageFile.GetFileFromPathAsync(filePath);
        lock (_sourceGate)
        {
            if (_disposed
                || cancellationToken.IsCancellationRequested
                || sourceVersion != _latestSourceVersion)
            {
                return false;
            }

            var mediaSource = MediaSource.CreateFromStorageFile(file);
            Volatile.Write(ref _activeSourceVersion, sourceVersion);
            _player.Source = mediaSource;
            AppLog.Info($"Queued media file: {file.Name}.");
            return true;
        }
    }

    public bool TrySetPosition(TimeSpan position)
    {
        try
        {
            _player.PlaybackSession.Position = position;
            return true;
        }
        catch (Exception exception)
        {
            AppLog.Error("Unable to seek media.", exception);
            return false;
        }
    }

    public void ClearSource()
    {
        lock (_sourceGate)
        {
            _latestSourceVersion++;
            Volatile.Write(ref _activeSourceVersion, 0);
            _player.Pause();
            _player.Source = null;
        }
    }

    public void Play() => _player.Play();

    public void Pause() => _player.Pause();

    public void UpdateMetadata(TrackData track)
    {
        try
        {
            var controls = _player.SystemMediaTransportControls;
            controls.IsEnabled = true;
            controls.DisplayUpdater.Type = MediaPlaybackType.Music;
            controls.DisplayUpdater.MusicProperties.Title = track.Title;
            controls.DisplayUpdater.MusicProperties.Artist = "本地音乐";
            controls.DisplayUpdater.MusicProperties.AlbumTitle = track.Extension;
            controls.DisplayUpdater.Update();
        }
        catch (Exception exception)
        {
            AppLog.Error("Failed to update system media metadata.", exception);
        }
    }

    public void UpdateTransportStatus(bool isPlaying)
    {
        try
        {
            _player.SystemMediaTransportControls.PlaybackStatus = isPlaying
                ? MediaPlaybackStatus.Playing
                : MediaPlaybackStatus.Paused;
        }
        catch
        {
            // System transport controls are optional on downlevel systems.
        }
    }

    public void Dispose()
    {
        lock (_sourceGate)
        {
            if (_disposed)
            {
                return;
            }

            _disposed = true;
            _latestSourceVersion++;
            Volatile.Write(ref _activeSourceVersion, 0);
            _player.Dispose();
        }
    }

    private void Dispatch(Action action)
    {
        _dispatcher.TryEnqueue(() => action());
    }

    private static PlaybackBackendState MapState(MediaPlaybackState state) =>
        state switch
        {
            MediaPlaybackState.Playing => PlaybackBackendState.Playing,
            MediaPlaybackState.Paused => PlaybackBackendState.Paused,
            _ => PlaybackBackendState.None
        };
}
