// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Collections.ObjectModel;
using System.Globalization;
using Microsoft.UI.Dispatching;
using MicaTune.Engine;
using MicaTune.Models;
using MicaTune.Services;

namespace MicaTune.ViewModels;

public sealed class PlayerViewModel : IDisposable
{
    private readonly LibraryService _libraryService;
    private readonly LibraryTrackCollection _library = new();
    private readonly CoverScheduler _coverScheduler;
    private readonly AppearanceState _appearance = new();
    private readonly PlaybackCoordinator _playback;

    private TrackItem? _currentTrack;
    private bool _disposed;

    public PlayerViewModel()
    {
        var dispatcher = DispatcherQueue.GetForCurrentThread()
            ?? throw new InvalidOperationException("PlayerViewModel must be created on the UI thread.");
        var coverCacheService = new CoverCacheService();
        _libraryService = new LibraryService(coverCacheService);
        _library.Changed += OnLibraryChanged;
        _coverScheduler = new CoverScheduler(
            coverCacheService,
            _library.Contains);
        _coverScheduler.CoverLoaded += OnCoverLoaded;

        _playback = new PlaybackCoordinator(
            dispatcher,
            new PlaybackStateService(),
            new PreferencesService(),
            _appearance);
        _playback.StateChanged += OnPlaybackStateChanged;
        _playback.TrackOpened += OnPlaybackTrackOpened;
        _playback.DurationUpdated += OnPlaybackDurationUpdated;
        _playback.OpenFailed += OnPlaybackOpenFailed;
        _playback.PlaybackFailed += OnPlaybackPlaybackFailed;
    }

    public event Action? StateChanged;

    public event Action? LibraryChanged;

    public event Action<UserNotification>? Notification;

    public ObservableCollection<TrackItem> FilteredTracks => _library.FilteredTracks;

    public IReadOnlyList<TrackItem> Tracks => _library.Tracks;

    public TrackItem? CurrentTrack => _currentTrack;

    public bool HasTracks => _library.HasTracks;

    public bool HasVisibleTracks => _library.HasVisibleTracks;

    public int TrackCount => _library.TrackCount;

    public int VisibleTrackCount => _library.VisibleTrackCount;

    public bool IsPlaying => _playback.IsPlaying;

    public bool IsBusy => _playback.IsBusy;

    public bool IsMuted => _playback.IsMuted;

    public bool Shuffle => _playback.Shuffle;

    public double Volume => _playback.Volume;

    public double VolumeWheelStepPercent => _playback.VolumeWheelStepPercent;

    public RepeatMode RepeatMode => _playback.RepeatMode;

    public AppThemeMode ThemeMode => _appearance.ThemeMode;

    public bool TransparencyEnabled => _appearance.TransparencyEnabled;

    public string? AccentColorHex => _appearance.AccentColorHex;

    public TimeSpan Position => _playback.Position;

    public TimeSpan Duration => _playback.Duration;

    public double ProgressValue => _playback.ProgressValue;

    public string SearchQuery => _library.SearchQuery;

    public string CurrentTitle => _currentTrack?.Title ?? "选择一首歌开始";

    public string CurrentMeta => _currentTrack is null
        ? "打开本地音乐文件或文件夹"
        : $"{_currentTrack.Extension} · {_currentTrack.RelativePath}";

    public string PlaybackStatusText => _currentTrack is null
        ? "准备播放"
        : IsPlaying
            ? "正在播放"
            : IsBusy
                ? "正在打开"
                : "已暂停";

    public string RepeatModeLabel => RepeatMode switch
    {
        RepeatMode.All => "列表循环",
        RepeatMode.One => "单曲循环",
        _ => "顺序播放"
    };

    public string ThemeModeLabel => _appearance.ThemeModeLabel;

    public async Task InitializeAsync()
    {
        var restoredTracks = _libraryService.Restore();
        _library.ReplaceAll(
            restoredTracks.Select(data => new TrackItem(data)));
        SyncPlaybackQueue();

        var savedTrackId = _playback.SavedCurrentTrackId
            ?.ToString(CultureInfo.InvariantCulture);
        var current = _library.FindById(savedTrackId)
            ?? _library.Tracks.FirstOrDefault();

        if (current is not null)
        {
            var startAt = string.Equals(current.Id, savedTrackId, StringComparison.Ordinal)
                ? _playback.SavedPosition
                : TimeSpan.Zero;
            _coverScheduler.QueueLoads(
                _library.Tracks,
                current,
                allowShellFallback: false);
            await SelectTrackAsync(
                current,
                autoplay: false,
                startAt,
                allowShellFallback: false);
        }
        else
        {
            StateChanged?.Invoke();
        }
    }

    public void ApplySearch(string? query)
    {
        _library.ApplySearch(query);
        StateChanged?.Invoke();
    }

    public async Task<int> AddFilesAsync(IEnumerable<string> filePaths)
    {
        var addedData = _libraryService.AddFiles(filePaths);
        return await AddTrackDataAsync(addedData);
    }

    public async Task<int> AddScannedFolderAsync(
        string folderPath,
        IReadOnlyList<string> files)
    {
        var addedData = _libraryService.AddScannedFolder(folderPath, files);
        return await AddTrackDataAsync(addedData);
    }

    public async Task<bool> OpenExternalFileAsync(string filePath)
    {
        string fullPath;
        try
        {
            fullPath = Path.GetFullPath(filePath);
        }
        catch
        {
            return false;
        }

        if (!File.Exists(fullPath))
        {
            return false;
        }

        var track = FindTrackByPath(fullPath);
        if (track is null)
        {
            var addedData = _libraryService.AddFiles(new[] { fullPath });
            if (addedData.Count > 0)
            {
                await AddTrackDataAsync(
                    addedData,
                    selectIfEmpty: false);
                track = FindTrackByPath(fullPath);
            }
        }

        if (track is null)
        {
            return false;
        }

        await SelectTrackAsync(track, autoplay: true, TimeSpan.Zero);
        return true;
    }

    public async Task<bool> RemoveTrackAsync(string trackId)
    {
        var track = _library.FindById(trackId);
        if (track is null)
        {
            return false;
        }

        var index = _library.IndexOf(track);
        var wasCurrent = ReferenceEquals(track, _currentTrack);
        if (!_libraryService.RemoveTrack(trackId))
        {
            return false;
        }

        _coverScheduler.Cancel(track);
        _library.Remove(track);
        SyncPlaybackQueue();
        StateChanged?.Invoke();

        if (wasCurrent && _library.TrackCount > 0)
        {
            var replacement = _library.Tracks[
                Math.Min(index, _library.TrackCount - 1)];
            await SelectTrackAsync(
                replacement,
                autoplay: false,
                TimeSpan.Zero);
        }
        else
        {
            SavePlaybackState();
        }

        return true;
    }

    public void ClearLibrary()
    {
        _coverScheduler.CancelAll();
        _libraryService.ClearTracks();
        _library.Clear();
        _playback.ClearQueue();
        SavePlaybackState();
        StateChanged?.Invoke();
    }

    public async Task SelectTrackAsync(
        TrackItem track,
        bool autoplay,
        TimeSpan? startAt = null,
        bool allowShellFallback = true)
    {
        if (!_library.Contains(track))
        {
            return;
        }

        var targetStart = startAt ?? TimeSpan.Zero;
        _coverScheduler.EnsureLoad(track, allowShellFallback);
        await _playback.SelectTrackAsync(
            track.Data,
            autoplay,
            targetStart);
    }

    public async Task TogglePlayPauseAsync()
    {
        await _playback.TogglePlayPauseAsync();
    }

    public async Task PlayAllAsync()
    {
        await _playback.PlayAllAsync();
    }

    public async Task NextAsync(bool showEndMessage = false)
    {
        if (_library.TrackCount == 0)
        {
            return;
        }

        var moved = await _playback.NextAsync();
        if (!moved && showEndMessage)
        {
            Notification?.Invoke(new UserNotification("已经到达队列末尾"));
        }
    }

    public async Task PreviousAsync()
    {
        await _playback.PreviousAsync();
    }

    public void SeekToFraction(double fraction)
    {
        _playback.SeekToFraction(fraction);
    }

    public void SeekBy(TimeSpan delta)
    {
        _playback.SeekBy(delta);
    }

    public void SetVolume(double value)
    {
        _playback.SetVolume(value);
    }

    public void SetVolumeWheelStepPercent(double value)
    {
        if (_playback.SetVolumeWheelStepPercent(value))
        {
            StateChanged?.Invoke();
        }
    }

    public void ToggleMute()
    {
        _playback.ToggleMute();
    }

    public void ToggleShuffle()
    {
        _playback.ToggleShuffle();
        Notification?.Invoke(new UserNotification(
            Shuffle ? "已开启随机播放" : "已关闭随机播放"));
    }

    public void CycleRepeatMode()
    {
        _playback.CycleRepeatMode();
        Notification?.Invoke(new UserNotification(RepeatModeLabel));
    }

    public void SetThemeMode(AppThemeMode mode)
    {
        if (_appearance.SetThemeMode(mode))
        {
            SavePreferences();
            StateChanged?.Invoke();
        }
    }

    public void SetTransparencyEnabled(bool enabled)
    {
        if (_appearance.SetTransparencyEnabled(enabled))
        {
            SavePreferences();
            StateChanged?.Invoke();
        }
    }

    public void SetAccentColor(string? colorHex)
    {
        if (_appearance.SetAccentColor(colorHex))
        {
            SavePreferences();
            StateChanged?.Invoke();
        }
    }

    public void SavePlaybackState()
    {
        _playback.SavePlaybackState();
    }

    public void SavePreferences()
    {
        _playback.SavePreferences();
    }

    public void SaveState()
    {
        _playback.SaveState();
    }

    public void Dispose()
    {
        if (_disposed)
        {
            return;
        }

        _disposed = true;
        _library.Changed -= OnLibraryChanged;
        _coverScheduler.CoverLoaded -= OnCoverLoaded;
        _playback.StateChanged -= OnPlaybackStateChanged;
        _playback.TrackOpened -= OnPlaybackTrackOpened;
        _playback.DurationUpdated -= OnPlaybackDurationUpdated;
        _playback.OpenFailed -= OnPlaybackOpenFailed;
        _playback.PlaybackFailed -= OnPlaybackPlaybackFailed;
        _coverScheduler.Dispose();
        _playback.Dispose();
    }

    private async Task<int> AddTrackDataAsync(
        IReadOnlyList<TrackData> addedData,
        bool selectIfEmpty = true)
    {
        var addedItems = addedData
            .Select(data => new TrackItem(data))
            .ToArray();
        if (!_library.Add(addedItems))
        {
            return 0;
        }

        SyncPlaybackQueue();
        _coverScheduler.QueueLoads(addedItems);
        if (selectIfEmpty && _currentTrack is null)
        {
            await SelectTrackAsync(
                _library.Tracks[0],
                autoplay: false,
                TimeSpan.Zero);
        }
        else
        {
            StateChanged?.Invoke();
        }

        SavePlaybackState();
        return addedItems.Length;
    }

    private TrackItem? FindTrackByPath(string filePath) =>
        _library.Tracks.FirstOrDefault(track =>
            string.Equals(
                track.FilePath,
                filePath,
                StringComparison.OrdinalIgnoreCase));

    private void SyncPlaybackQueue()
    {
        _playback.SetQueue(
            _library.Tracks.Select(track => track.Data).ToArray());
    }

    private void OnLibraryChanged()
    {
        if (!_disposed)
        {
            LibraryChanged?.Invoke();
        }
    }

    private void OnCoverLoaded(TrackItem track)
    {
        if (!_disposed && ReferenceEquals(track, _currentTrack))
        {
            StateChanged?.Invoke();
        }
    }

    private void OnPlaybackStateChanged()
    {
        if (_disposed)
        {
            return;
        }

        SynchronizeCurrentTrack();
        StateChanged?.Invoke();
    }

    private void OnPlaybackTrackOpened(
        TrackData data,
        TimeSpan duration)
    {
        if (_disposed)
        {
            return;
        }

        var track = _library.FindById(data.Id);
        if (track is not null)
        {
            track.SetDuration(duration);
            _coverScheduler.EnsureLoad(track, allowShellFallback: false);
        }
    }

    private void OnPlaybackDurationUpdated(
        TrackData data,
        TimeSpan duration)
    {
        if (!_disposed)
        {
            _library.FindById(data.Id)?.SetDuration(duration);
        }
    }

    private void OnPlaybackOpenFailed(
        TrackData track,
        Exception exception)
    {
        if (_disposed)
        {
            return;
        }

        AppLog.Error($"Unable to open media file: {track.FilePath}", exception);
        Notification?.Invoke(new UserNotification(
            $"无法打开《{track.Title}》，文件可能已被移动或删除。",
            IsError: true));
    }

    private void OnPlaybackPlaybackFailed(
        string message,
        TrackData? track)
    {
        if (_disposed)
        {
            return;
        }

        var title = track?.Title ?? CurrentTitle;
        Notification?.Invoke(new UserNotification(
            $"无法播放《{title}》，当前文件格式不受支持或文件已损坏。",
            IsError: true));
        AppLog.Info($"Playback failure surfaced to UI: {message}");
    }

    private void SynchronizeCurrentTrack()
    {
        var currentId = _playback.CurrentTrack?.Id;
        if (string.Equals(_currentTrack?.Id, currentId, StringComparison.Ordinal))
        {
            return;
        }

        _currentTrack = _library.FindById(currentId);
    }
}
