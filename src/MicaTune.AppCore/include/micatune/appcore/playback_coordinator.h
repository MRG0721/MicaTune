// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "micatune/appcore/clock.h"
#include "micatune/appcore/config_facade.h"
#include "micatune/appcore/models.h"
#include "micatune/playback/backend.h"
#include "micatune/playback/engine.h"
#include "micatune/playback/executor.h"

namespace micatune::appcore {

inline constexpr std::chrono::seconds kPlaybackPositionSaveInterval{5};
inline constexpr std::chrono::milliseconds kPlaybackSeekSaveInterval{350};

struct PlaybackRestoreResult {
    ConfigLoadResult<AppPreferences> preferences;
    ConfigLoadResult<AppPlaybackState> playback_state;
    std::optional<playback::TrackId> selected_track_id;
    double selected_position_seconds = 0.0;
    bool selected_saved_track = false;
};

struct SaveStateResult {
    SaveResult playback_state;
    SaveResult preferences;

    [[nodiscard]] bool IsSuccess() const noexcept {
        return playback_state.IsSuccess()
            && preferences.IsSuccess();
    }
};

class PlaybackCoordinator final {
public:
    using SaveResultCallback = std::function<void(const SaveResult&)>;

    PlaybackCoordinator(
        ConfigFacade& config,
        std::shared_ptr<playback::IPlaybackBackend> backend,
        std::shared_ptr<playback::IPlaybackExecutor> executor = {},
        std::shared_ptr<IClock> clock = {},
        SaveResultCallback save_result_callback = {});
    ~PlaybackCoordinator();

    PlaybackCoordinator(const PlaybackCoordinator&) = delete;
    PlaybackCoordinator& operator=(const PlaybackCoordinator&) = delete;

    [[nodiscard]] PlaybackRestoreResult Restore(
        std::span<const playback::TrackData> tracks = {});
    [[nodiscard]] bool IsRestored() const noexcept;
    [[nodiscard]] bool IsDisposed() const noexcept;

    [[nodiscard]] AppPreferences Preferences() const;
    [[nodiscard]] std::shared_ptr<const playback::PlaybackSnapshot>
    Snapshot() const noexcept;

    [[nodiscard]] SaveResult SetVolume(double volume);
    [[nodiscard]] SaveResult SetVolumeWheelStepPercent(double percent);
    [[nodiscard]] SaveResult ToggleMute();
    [[nodiscard]] SaveResult ToggleShuffle();
    [[nodiscard]] SaveResult CycleRepeatMode();
    [[nodiscard]] SaveResult SetThemeMode(AppThemeMode mode);
    [[nodiscard]] SaveResult SetTransparencyEnabled(bool enabled);
    [[nodiscard]] SaveResult SetAccentColor(
        std::optional<std::string> accent_color_hex);

    void SetQueue(std::vector<playback::TrackData> tracks);
    void ClearQueue();
    [[nodiscard]] bool RemoveTrackFromQueue(playback::TrackId track_id);

    [[nodiscard]] std::future<playback::PlaybackSelectionResult>
    SelectTrack(
        playback::TrackData track,
        bool autoplay,
        playback::PlaybackDuration start_at = playback::zero_duration);
    [[nodiscard]] std::future<void> TogglePlayPause();
    [[nodiscard]] std::future<void> PlayAll();
    [[nodiscard]] std::future<bool> Next();
    [[nodiscard]] std::future<void> Previous();
    [[nodiscard]] std::shared_future<bool> SeekToFraction(
        double fraction);
    [[nodiscard]] std::shared_future<bool> SeekBy(
        playback::PlaybackDuration delta);
    [[nodiscard]] std::future<void> Flush();

    [[nodiscard]] SaveResult SavePlaybackState();
    [[nodiscard]] SaveResult SavePreferences();
    [[nodiscard]] SaveStateResult SaveState();

    void Dispose();

private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};

} // namespace micatune::appcore
