// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "micatune/appcore/playback_coordinator.h"

#include "mapping_utils.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <future>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace micatune::appcore {

namespace {

namespace playback = micatune::playback;
namespace runtime = micatune::runtime;

using TimePoint = IClock::TimePoint;

template <typename T>
std::future<T> ReadyFuture(T value) {
    std::promise<T> promise;
    promise.set_value(std::move(value));
    return promise.get_future();
}

std::future<void> ReadyVoidFuture() {
    std::promise<void> promise;
    promise.set_value();
    return promise.get_future();
}

double NormalizeVolume(double volume) noexcept {
    if (!std::isfinite(volume)) {
        return 0.0;
    }

    return std::clamp(volume, 0.0, 1.0);
}

double NormalizeVolumeWheelStepPercent(double value) noexcept {
    if (!std::isfinite(value)) {
        return kDefaultVolumeWheelStepPercent;
    }

    return std::clamp(
        value,
        kMinimumVolumeWheelStepPercent,
        kMaximumVolumeWheelStepPercent);
}

double NormalizePositionSeconds(double value) noexcept {
    if (!std::isfinite(value) || value < 0.0) {
        return 0.0;
    }

    return value;
}

playback::RepeatMode NormalizeRepeatMode(
    playback::RepeatMode mode) noexcept {
    switch (mode) {
    case playback::RepeatMode::All:
    case playback::RepeatMode::One:
    case playback::RepeatMode::Off:
        return mode;
    default:
        return playback::RepeatMode::All;
    }
}

AppThemeMode NormalizeThemeMode(AppThemeMode mode) noexcept {
    switch (mode) {
    case AppThemeMode::System:
    case AppThemeMode::Light:
    case AppThemeMode::Dark:
        return mode;
    default:
        return AppThemeMode::System;
    }
}

std::optional<std::string> NormalizeAccentColor(
    const std::optional<std::string>& value) {
    if (!value.has_value()) {
        return std::nullopt;
    }

    return detail::NormalizeHex(*value);
}

AppPreferences NormalizePreferences(AppPreferences preferences) {
    preferences.repeat_mode =
        NormalizeRepeatMode(preferences.repeat_mode);
    preferences.volume = NormalizeVolume(preferences.volume);
    preferences.volume_wheel_step_percent =
        NormalizeVolumeWheelStepPercent(
            preferences.volume_wheel_step_percent);
    preferences.theme_mode =
        NormalizeThemeMode(preferences.theme_mode);
    preferences.accent_color_hex =
        NormalizeAccentColor(preferences.accent_color_hex);
    return preferences;
}

playback::PlaybackDuration DurationFromSeconds(double seconds) noexcept {
    if (!std::isfinite(seconds) || seconds <= 0.0) {
        return playback::zero_duration;
    }

    constexpr double ticks_per_second = 10'000'000.0;
    const double ticks = seconds * ticks_per_second;
    const auto max_ticks = static_cast<double>(
        playback::PlaybackDuration::max().count());
    if (!std::isfinite(ticks) || ticks >= max_ticks) {
        return playback::PlaybackDuration::max();
    }

    return playback::PlaybackDuration{
        static_cast<std::int64_t>(ticks)};
}

AppPlaybackState BuildPlaybackState(
    const playback::PlaybackSnapshot& snapshot) {
    AppPlaybackState state;
    if (snapshot.current_track.has_value()) {
        state.current_track_id = snapshot.current_track->id;
    }

    constexpr double ticks_per_second = 10'000'000.0;
    const double position_seconds =
        static_cast<double>(snapshot.position.count())
        / ticks_per_second;
    state.position_seconds =
        std::isfinite(position_seconds) && position_seconds >= 0.0
            ? position_seconds
            : 0.0;
    return state;
}

bool ContainsTrack(
    const std::vector<playback::TrackData>& tracks,
    playback::TrackId track_id) {
    return std::any_of(
        tracks.begin(),
        tracks.end(),
        [track_id](const playback::TrackData& track) {
            return track.id == track_id;
        });
}

SaveResult DisposedFailure(SaveScope scope) {
    return SaveResult::Failure(
        scope,
        runtime::Error::Make(
            runtime::ErrorCode::Unavailable,
            "Playback coordinator has been disposed."));
}

} // namespace

struct PlaybackCoordinator::Impl {
    Impl(
        ConfigFacade& config,
        std::shared_ptr<playback::IPlaybackBackend> backend,
        std::shared_ptr<playback::IPlaybackExecutor> executor,
        std::shared_ptr<IClock> clock,
        SaveResultCallback save_result_callback)
        : _config(config),
          _executor(
              executor
                  ? std::move(executor)
                  : std::make_shared<
                      playback::SerialPlaybackExecutor>()),
          _clock(
              clock
                  ? std::move(clock)
                  : std::make_shared<SteadyClock>()),
          _save_callback(std::move(save_result_callback)),
          _preferences_load(_config.LoadPreferences()),
          _playback_state_load(_config.LoadPlaybackState()),
          _preferences(
              NormalizePreferences(_preferences_load.value)),
          _saved_track_id(
              _playback_state_load.value.current_track_id),
          _saved_position_seconds(
              NormalizePositionSeconds(
                  _playback_state_load.value.position_seconds)) {
        if (!backend) {
            throw std::invalid_argument(
                "Playback backend must not be null.");
        }

        playback::PlaybackOptions options;
        options.volume = _preferences.volume;
        options.is_muted = _preferences.is_muted;
        options.shuffle = _preferences.shuffle;
        options.repeat_mode = _preferences.repeat_mode;
        options.event_callback =
            [this](const playback::PlaybackEvent& event) {
                OnEngineEvent(event);
            };

        _engine = std::make_unique<playback::PlaybackEngine>(
            std::move(backend),
            std::move(options),
            _executor);
    }

    ~Impl() {
        Dispose();
    }

    PlaybackRestoreResult Restore(
        std::span<const playback::TrackData> tracks) {
        std::vector<playback::TrackData> queue;
        std::optional<playback::TrackData> selected;
        double selected_position = 0.0;

        PlaybackRestoreResult result;
        {
            std::lock_guard lock(_mutex);
            if (_disposed.load(std::memory_order_acquire)) {
                result.preferences = _preferences_load;
                result.playback_state = _playback_state_load;
                return result;
            }
            if (_restored) {
                return _restore_result;
            }

            queue.assign(tracks.begin(), tracks.end());

            const playback::TrackData* chosen = nullptr;
            if (_saved_track_id.has_value()) {
                const auto found = std::find_if(
                    queue.begin(),
                    queue.end(),
                    [this](const playback::TrackData& track) {
                        return track.id == *_saved_track_id;
                    });
                if (found != queue.end()) {
                    chosen = &*found;
                    selected_position = _saved_position_seconds;
                    result.selected_saved_track = true;
                }
            }

            if (chosen == nullptr && !queue.empty()) {
                chosen = &queue.front();
                selected_position = 0.0;
                result.selected_saved_track = false;
            }

            if (chosen != nullptr) {
                selected = *chosen;
                result.selected_track_id = chosen->id;
                _current_track_id = chosen->id;
            } else {
                result.selected_track_id.reset();
                _current_track_id.reset();
            }

            result.selected_position_seconds = selected_position;
            result.preferences = _preferences_load;
            result.preferences.value = _preferences;
            result.playback_state = _playback_state_load;

            _queue = queue;
            _restored = true;
            _suppress_state_save_count = selected.has_value() ? 1 : 0;
            _restore_result = result;
        }

        _engine->SetQueue(std::move(queue));
        if (selected.has_value()) {
            static_cast<void>(_engine->SelectTrack(
                *selected,
                false,
                DurationFromSeconds(selected_position)));
        }

        return result;
    }

    [[nodiscard]] bool IsRestored() const noexcept {
        std::lock_guard lock(_mutex);
        return _restored;
    }

    [[nodiscard]] bool IsDisposed() const noexcept {
        return _disposed.load(std::memory_order_acquire);
    }

    [[nodiscard]] AppPreferences Preferences() const {
        std::lock_guard lock(_mutex);
        return _preferences;
    }

    [[nodiscard]] std::shared_ptr<
        const playback::PlaybackSnapshot>
    Snapshot() const noexcept {
        if (_disposed.load(std::memory_order_acquire)
            || _engine == nullptr) {
            return nullptr;
        }

        return _engine->Snapshot();
    }

    [[nodiscard]] SaveResult SetVolume(double volume) {
        const auto normalized = NormalizeVolume(volume);
        {
            std::lock_guard lock(_mutex);
            if (_disposed.load(std::memory_order_acquire)) {
                return DisposedFailure(SaveScope::Preferences);
            }

            _preferences.volume = normalized;
            _preferences.is_muted = false;
        }

        static_cast<void>(_engine->SetVolume(normalized));
        return SavePreferences();
    }

    [[nodiscard]] SaveResult SetVolumeWheelStepPercent(
        double percent) {
        const auto normalized =
            NormalizeVolumeWheelStepPercent(percent);
        {
            std::lock_guard lock(_mutex);
            if (_disposed.load(std::memory_order_acquire)) {
                return DisposedFailure(SaveScope::Preferences);
            }

            _preferences.volume_wheel_step_percent = normalized;
        }

        return SavePreferences();
    }

    [[nodiscard]] SaveResult ToggleMute() {
        {
            std::lock_guard lock(_mutex);
            if (_disposed.load(std::memory_order_acquire)) {
                return DisposedFailure(SaveScope::Preferences);
            }

            _preferences.is_muted = !_preferences.is_muted;
        }

        static_cast<void>(_engine->ToggleMute());
        return SavePreferences();
    }

    [[nodiscard]] SaveResult ToggleShuffle() {
        {
            std::lock_guard lock(_mutex);
            if (_disposed.load(std::memory_order_acquire)) {
                return DisposedFailure(SaveScope::Preferences);
            }

            _preferences.shuffle = !_preferences.shuffle;
        }

        static_cast<void>(_engine->ToggleShuffle());
        return SavePreferences();
    }

    [[nodiscard]] SaveResult CycleRepeatMode() {
        {
            std::lock_guard lock(_mutex);
            if (_disposed.load(std::memory_order_acquire)) {
                return DisposedFailure(SaveScope::Preferences);
            }

            switch (_preferences.repeat_mode) {
            case playback::RepeatMode::All:
                _preferences.repeat_mode =
                    playback::RepeatMode::One;
                break;
            case playback::RepeatMode::One:
                _preferences.repeat_mode =
                    playback::RepeatMode::Off;
                break;
            default:
                _preferences.repeat_mode =
                    playback::RepeatMode::All;
                break;
            }
        }

        static_cast<void>(_engine->CycleRepeatMode());
        return SavePreferences();
    }

    [[nodiscard]] SaveResult SetThemeMode(AppThemeMode mode) {
        {
            std::lock_guard lock(_mutex);
            if (_disposed.load(std::memory_order_acquire)) {
                return DisposedFailure(SaveScope::Preferences);
            }

            _preferences.theme_mode = NormalizeThemeMode(mode);
        }

        return SavePreferences();
    }

    [[nodiscard]] SaveResult SetTransparencyEnabled(bool enabled) {
        {
            std::lock_guard lock(_mutex);
            if (_disposed.load(std::memory_order_acquire)) {
                return DisposedFailure(SaveScope::Preferences);
            }

            _preferences.transparency_enabled = enabled;
        }

        return SavePreferences();
    }

    [[nodiscard]] SaveResult SetAccentColor(
        std::optional<std::string> accent_color_hex) {
        const auto normalized =
            NormalizeAccentColor(accent_color_hex);
        {
            std::lock_guard lock(_mutex);
            if (_disposed.load(std::memory_order_acquire)) {
                return DisposedFailure(SaveScope::Preferences);
            }

            _preferences.accent_color_hex = normalized;
        }

        return SavePreferences();
    }

    void SetQueue(std::vector<playback::TrackData> tracks) {
        std::optional<playback::TrackData> replacement;
        bool should_save_null = false;
        std::vector<playback::TrackData> engine_tracks;

        {
            std::lock_guard lock(_mutex);
            if (_disposed.load(std::memory_order_acquire)) {
                return;
            }

            auto effective_current = _current_track_id;
            if (!effective_current.has_value()) {
                const auto snapshot = _engine->Snapshot();
                if (snapshot != nullptr
                    && snapshot->current_track.has_value()) {
                    effective_current =
                        snapshot->current_track->id;
                }
            }

            std::size_t old_index = 0;
            bool current_removed = false;
            if (effective_current.has_value()) {
                const auto found = std::find_if(
                    _queue.begin(),
                    _queue.end(),
                    [effective_current](
                        const playback::TrackData& track) {
                        return track.id == *effective_current;
                    });
                if (found != _queue.end()) {
                    old_index = static_cast<std::size_t>(
                        std::distance(_queue.begin(), found));
                }
                current_removed =
                    !ContainsTrack(tracks, *effective_current);
            }

            if (current_removed) {
                if (!tracks.empty()) {
                    replacement = tracks[std::min(
                        old_index,
                        tracks.size() - 1)];
                    _current_track_id = replacement->id;
                } else {
                    _current_track_id.reset();
                    should_save_null = true;
                }
            } else if (effective_current.has_value()) {
                _current_track_id = effective_current;
            }

            engine_tracks = tracks;
            _queue = std::move(tracks);
        }

        _engine->SetQueue(std::move(engine_tracks));
        if (replacement.has_value()) {
            static_cast<void>(_engine->SelectTrack(
                *replacement,
                false,
                playback::zero_duration));
        } else if (should_save_null) {
            PostPlaybackStateSave();
        }
    }

    void ClearQueue() {
        {
            std::lock_guard lock(_mutex);
            if (_disposed.load(std::memory_order_acquire)) {
                return;
            }

            _queue.clear();
            _current_track_id.reset();
        }

        static_cast<void>(_engine->ClearQueue());
        PostPlaybackStateSave();
    }

    [[nodiscard]] bool RemoveTrackFromQueue(
        playback::TrackId track_id) {
        std::optional<playback::TrackData> replacement;
        bool should_save = true;
        std::vector<playback::TrackData> engine_tracks;

        {
            std::lock_guard lock(_mutex);
            if (_disposed.load(std::memory_order_acquire)) {
                return false;
            }

            const auto found = std::find_if(
                _queue.begin(),
                _queue.end(),
                [track_id](const playback::TrackData& track) {
                    return track.id == track_id;
                });
            if (found == _queue.end()) {
                return false;
            }

            const auto removed_index =
                static_cast<std::size_t>(
                    std::distance(_queue.begin(), found));

            auto effective_current = _current_track_id;
            if (!effective_current.has_value()) {
                const auto snapshot = _engine->Snapshot();
                if (snapshot != nullptr
                    && snapshot->current_track.has_value()) {
                    effective_current =
                        snapshot->current_track->id;
                }
            }

            const bool removed_current =
                effective_current.has_value()
                && *effective_current == track_id;
            _queue.erase(found);

            if (removed_current) {
                if (!_queue.empty()) {
                    replacement = _queue[std::min(
                        removed_index,
                        _queue.size() - 1)];
                    _current_track_id = replacement->id;
                } else {
                    _current_track_id.reset();
                }
            } else if (effective_current.has_value()) {
                _current_track_id = effective_current;
            }

            engine_tracks = _queue;
        }

        _engine->SetQueue(std::move(engine_tracks));
        if (replacement.has_value()) {
            should_save = false;
            static_cast<void>(_engine->SelectTrack(
                *replacement,
                false,
                playback::zero_duration));
        }

        if (should_save) {
            PostPlaybackStateSave();
        }

        return true;
    }

    [[nodiscard]] std::future<playback::PlaybackSelectionResult>
    SelectTrack(
        playback::TrackData track,
        bool autoplay,
        playback::PlaybackDuration start_at) {
        {
            std::lock_guard lock(_mutex);
            if (_disposed.load(std::memory_order_acquire)) {
                return ReadyFuture(
                    playback::PlaybackSelectionResult::Superseded);
            }

            if (ContainsTrack(_queue, track.id)) {
                _current_track_id = track.id;
            }
        }

        return _engine->SelectTrack(
            std::move(track),
            autoplay,
            start_at);
    }

    [[nodiscard]] std::future<void> TogglePlayPause() {
        if (_disposed.load(std::memory_order_acquire)) {
            return ReadyVoidFuture();
        }

        return _engine->TogglePlayPause();
    }

    [[nodiscard]] std::future<void> PlayAll() {
        if (_disposed.load(std::memory_order_acquire)) {
            return ReadyVoidFuture();
        }

        return _engine->PlayAll();
    }

    [[nodiscard]] std::future<bool> Next() {
        if (_disposed.load(std::memory_order_acquire)) {
            return ReadyFuture(false);
        }

        return _engine->Next();
    }

    [[nodiscard]] std::future<void> Previous() {
        if (_disposed.load(std::memory_order_acquire)) {
            return ReadyVoidFuture();
        }

        return _engine->Previous();
    }

    [[nodiscard]] std::shared_future<bool> SeekToFraction(
        double fraction) {
        if (_disposed.load(std::memory_order_acquire)) {
            return ReadyFuture(false).share();
        }

        auto future = _engine->SeekToFraction(fraction).share();
        PostSeekPersistence(future);
        return future;
    }

    [[nodiscard]] std::shared_future<bool> SeekBy(
        playback::PlaybackDuration delta) {
        if (_disposed.load(std::memory_order_acquire)) {
            return ReadyFuture(false).share();
        }

        auto future = _engine->SeekBy(delta).share();
        PostSeekPersistence(future);
        return future;
    }

    [[nodiscard]] std::future<void> Flush() {
        if (_disposed.load(std::memory_order_acquire)) {
            return ReadyVoidFuture();
        }

        return _engine->Flush();
    }

    [[nodiscard]] SaveResult SavePlaybackState() {
        if (_disposed.load(std::memory_order_acquire)) {
            return DisposedFailure(SaveScope::PlaybackState);
        }

        return SavePlaybackStateAt(_clock->Now());
    }

    [[nodiscard]] SaveResult SavePreferences() {
        AppPreferences preferences;
        {
            std::lock_guard lock(_mutex);
            if (_disposed.load(std::memory_order_acquire)) {
                return DisposedFailure(SaveScope::Preferences);
            }

            preferences = _preferences;
        }

        auto result = _config.SavePreferences(preferences);
        PublishSaveResult(result);
        return result;
    }

    [[nodiscard]] SaveStateResult SaveState() {
        SaveStateResult result;
        result.playback_state = SavePlaybackState();
        result.preferences = SavePreferences();
        return result;
    }

    void Dispose() {
        if (_disposed.exchange(true, std::memory_order_acq_rel)) {
            return;
        }

        std::shared_ptr<const playback::PlaybackSnapshot> snapshot;
        AppPreferences preferences;
        {
            std::lock_guard lock(_mutex);
            if (_engine != nullptr) {
                snapshot = _engine->Snapshot();
            }
            preferences = _preferences;
        }

        if (snapshot != nullptr) {
            const auto result = _config.SavePlaybackState(
                BuildPlaybackState(*snapshot));
            PublishSaveResult(result);
        }

        const auto preferences_result =
            _config.SavePreferences(preferences);
        PublishSaveResult(preferences_result);

        if (_engine != nullptr) {
            _engine.reset();
        }
    }

private:
    void OnEngineEvent(const playback::PlaybackEvent& event) {
        if (_disposed.load(std::memory_order_acquire)) {
            return;
        }

        const auto snapshot = _engine->Snapshot();
        {
            std::lock_guard lock(_mutex);
            if (!_disposed.load(std::memory_order_acquire)) {
                if (snapshot != nullptr
                    && snapshot->current_track.has_value()) {
                    _current_track_id =
                        snapshot->current_track->id;
                } else {
                    _current_track_id.reset();
                }
            }
        }

        std::visit(
            [this](const auto& engine_event) {
                using Event = std::decay_t<decltype(engine_event)>;
                if constexpr (std::is_same_v<
                                  Event,
                                  playback::StateSaveRequestedEvent>) {
                    if (ConsumeSuppressedStateSave()) {
                        return;
                    }
                    static_cast<void>(SavePlaybackState());
                } else if constexpr (std::is_same_v<
                                         Event,
                                         playback::PlayingChangedEvent>) {
                    if (!engine_event.is_playing) {
                        static_cast<void>(SavePlaybackState());
                    }
                } else if constexpr (std::is_same_v<
                                         Event,
                                         playback::PositionUpdatedEvent>) {
                    TrySavePlaybackStateThrottled(
                        kPlaybackPositionSaveInterval);
                }
            },
            event);
    }

    [[nodiscard]] bool ConsumeSuppressedStateSave() noexcept {
        std::lock_guard lock(_mutex);
        if (_suppress_state_save_count == 0) {
            return false;
        }

        --_suppress_state_save_count;
        return true;
    }

    [[nodiscard]] SaveResult SavePlaybackStateAt(TimePoint now) {
        const auto snapshot = _engine->Snapshot();
        const AppPlaybackState state =
            snapshot != nullptr
                ? BuildPlaybackState(*snapshot)
                : AppPlaybackState{};
        {
            std::lock_guard lock(_mutex);
            if (_disposed.load(std::memory_order_acquire)) {
                return DisposedFailure(SaveScope::PlaybackState);
            }

            _last_state_save_at = now;
        }

        auto result = _config.SavePlaybackState(state);
        PublishSaveResult(result);
        return result;
    }

    void TrySavePlaybackStateThrottled(
        std::chrono::steady_clock::duration interval) {
        TimePoint now;
        {
            std::lock_guard lock(_mutex);
            if (_disposed.load(std::memory_order_acquire)) {
                return;
            }

            now = _clock->Now();
            if (_last_state_save_at.has_value()
                && now - *_last_state_save_at < interval) {
                return;
            }
        }

        static_cast<void>(SavePlaybackStateAt(now));
    }

    void PostSeekPersistence(std::shared_future<bool> future) {
        _executor->Post(
            [this, future = std::move(future)] {
                if (_disposed.load(std::memory_order_acquire)) {
                    return;
                }
                if (future.wait_for(std::chrono::seconds(0))
                    != std::future_status::ready) {
                    return;
                }
                if (!future.get()) {
                    return;
                }

                TrySavePlaybackStateThrottled(
                    kPlaybackSeekSaveInterval);
            });
    }

    void PostPlaybackStateSave() {
        _executor->Post([this] {
            if (!_disposed.load(std::memory_order_acquire)) {
                static_cast<void>(SavePlaybackState());
            }
        });
    }

    void PublishSaveResult(const SaveResult& result) {
        if (!_save_callback) {
            return;
        }

        try {
            _save_callback(result);
        } catch (...) {
            // Save-result observers must not break persistence.
        }
    }

    ConfigFacade& _config;
    std::shared_ptr<playback::IPlaybackExecutor> _executor;
    std::shared_ptr<IClock> _clock;
    SaveResultCallback _save_callback;
    ConfigLoadResult<AppPreferences> _preferences_load;
    ConfigLoadResult<AppPlaybackState> _playback_state_load;
    AppPreferences _preferences;
    std::optional<playback::TrackId> _saved_track_id;
    double _saved_position_seconds = 0.0;

    mutable std::mutex _mutex;
    std::vector<playback::TrackData> _queue;
    std::optional<playback::TrackId> _current_track_id;
    std::optional<TimePoint> _last_state_save_at;
    std::size_t _suppress_state_save_count = 0;
    bool _restored = false;
    PlaybackRestoreResult _restore_result;
    std::atomic_bool _disposed{false};
    std::unique_ptr<playback::PlaybackEngine> _engine;
};

PlaybackCoordinator::PlaybackCoordinator(
    ConfigFacade& config,
    std::shared_ptr<playback::IPlaybackBackend> backend,
    std::shared_ptr<playback::IPlaybackExecutor> executor,
    std::shared_ptr<IClock> clock,
    SaveResultCallback save_result_callback)
    : _impl(std::make_unique<Impl>(
          config,
          std::move(backend),
          std::move(executor),
          std::move(clock),
          std::move(save_result_callback))) {}

PlaybackCoordinator::~PlaybackCoordinator() {
    if (_impl != nullptr) {
        _impl->Dispose();
    }
}

PlaybackRestoreResult PlaybackCoordinator::Restore(
    std::span<const playback::TrackData> tracks) {
    return _impl->Restore(tracks);
}

bool PlaybackCoordinator::IsRestored() const noexcept {
    return _impl->IsRestored();
}

bool PlaybackCoordinator::IsDisposed() const noexcept {
    return _impl->IsDisposed();
}

AppPreferences PlaybackCoordinator::Preferences() const {
    return _impl->Preferences();
}

std::shared_ptr<const playback::PlaybackSnapshot>
PlaybackCoordinator::Snapshot() const noexcept {
    return _impl->Snapshot();
}

SaveResult PlaybackCoordinator::SetVolume(double volume) {
    return _impl->SetVolume(volume);
}

SaveResult PlaybackCoordinator::SetVolumeWheelStepPercent(
    double percent) {
    return _impl->SetVolumeWheelStepPercent(percent);
}

SaveResult PlaybackCoordinator::ToggleMute() {
    return _impl->ToggleMute();
}

SaveResult PlaybackCoordinator::ToggleShuffle() {
    return _impl->ToggleShuffle();
}

SaveResult PlaybackCoordinator::CycleRepeatMode() {
    return _impl->CycleRepeatMode();
}

SaveResult PlaybackCoordinator::SetThemeMode(AppThemeMode mode) {
    return _impl->SetThemeMode(mode);
}

SaveResult PlaybackCoordinator::SetTransparencyEnabled(bool enabled) {
    return _impl->SetTransparencyEnabled(enabled);
}

SaveResult PlaybackCoordinator::SetAccentColor(
    std::optional<std::string> accent_color_hex) {
    return _impl->SetAccentColor(std::move(accent_color_hex));
}

void PlaybackCoordinator::SetQueue(
    std::vector<playback::TrackData> tracks) {
    _impl->SetQueue(std::move(tracks));
}

void PlaybackCoordinator::ClearQueue() {
    _impl->ClearQueue();
}

bool PlaybackCoordinator::RemoveTrackFromQueue(
    playback::TrackId track_id) {
    return _impl->RemoveTrackFromQueue(track_id);
}

std::future<playback::PlaybackSelectionResult>
PlaybackCoordinator::SelectTrack(
    playback::TrackData track,
    bool autoplay,
    playback::PlaybackDuration start_at) {
    return _impl->SelectTrack(
        std::move(track),
        autoplay,
        start_at);
}

std::future<void> PlaybackCoordinator::TogglePlayPause() {
    return _impl->TogglePlayPause();
}

std::future<void> PlaybackCoordinator::PlayAll() {
    return _impl->PlayAll();
}

std::future<bool> PlaybackCoordinator::Next() {
    return _impl->Next();
}

std::future<void> PlaybackCoordinator::Previous() {
    return _impl->Previous();
}

std::shared_future<bool> PlaybackCoordinator::SeekToFraction(
    double fraction) {
    return _impl->SeekToFraction(fraction);
}

std::shared_future<bool> PlaybackCoordinator::SeekBy(
    playback::PlaybackDuration delta) {
    return _impl->SeekBy(delta);
}

std::future<void> PlaybackCoordinator::Flush() {
    return _impl->Flush();
}

SaveResult PlaybackCoordinator::SavePlaybackState() {
    return _impl->SavePlaybackState();
}

SaveResult PlaybackCoordinator::SavePreferences() {
    return _impl->SavePreferences();
}

SaveStateResult PlaybackCoordinator::SaveState() {
    return _impl->SaveState();
}

void PlaybackCoordinator::Dispose() {
    _impl->Dispose();
}

} // namespace micatune::appcore
