// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cstddef>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "micatune/playback/backend.h"
#include "micatune/playback/executor.h"
#include "micatune/playback/types.h"

namespace micatune::playback {

struct PlaybackSnapshot {
    std::shared_ptr<const std::vector<TrackData>> tracks;
    std::optional<TrackData> current_track;
    bool is_playing = false;
    bool is_busy = false;
    bool is_muted = false;
    bool shuffle = false;
    double volume = 0.0;
    RepeatMode repeat_mode = RepeatMode::All;
    PlaybackDuration position{};
    PlaybackDuration duration{};
    double progress_value = 0.0;

    std::size_t TrackCount() const noexcept {
        return tracks ? tracks->size() : 0;
    }
};

struct StateChangedEvent {};

struct StateSaveRequestedEvent {};

struct PlayingChangedEvent {
    bool is_playing = false;
};

struct PositionUpdatedEvent {
    PlaybackDuration position{};
};

struct TrackOpenedEvent {
    TrackData track;
    PlaybackDuration duration{};
};

struct DurationUpdatedEvent {
    TrackData track;
    PlaybackDuration duration{};
};

struct OpenFailedEvent {
    TrackData track;
    std::string message;
};

struct PlaybackFailedEvent {
    std::string message;
    std::optional<TrackData> track;
};

using PlaybackEvent = std::variant<
    StateChangedEvent,
    StateSaveRequestedEvent,
    PlayingChangedEvent,
    PositionUpdatedEvent,
    TrackOpenedEvent,
    DurationUpdatedEvent,
    OpenFailedEvent,
    PlaybackFailedEvent>;

using PlaybackEventCallback = std::function<void(const PlaybackEvent&)>;

struct PlaybackOptions {
    double volume = 0.8;
    bool is_muted = false;
    bool shuffle = false;
    RepeatMode repeat_mode = RepeatMode::All;
    PlaybackEventCallback event_callback;
    std::shared_ptr<IRandomSource> random_source;
};

class PlaybackEngine final {
public:
    PlaybackEngine(
        std::shared_ptr<IPlaybackBackend> backend,
        PlaybackOptions options = {},
        std::shared_ptr<IPlaybackExecutor> executor = {});
    ~PlaybackEngine();

    PlaybackEngine(const PlaybackEngine&) = delete;
    PlaybackEngine& operator=(const PlaybackEngine&) = delete;

    std::future<void> SetQueue(std::vector<TrackData> tracks);
    std::future<void> ClearQueue();
    std::future<PlaybackSelectionResult> SelectTrack(
        TrackData track,
        bool autoplay,
        PlaybackDuration start_at = zero_duration);
    std::future<void> TogglePlayPause();
    std::future<void> PlayAll();
    std::future<bool> Next();
    std::future<void> Previous();
    std::future<bool> SeekToFraction(double fraction);
    std::future<bool> SeekBy(PlaybackDuration delta);
    std::future<void> SetVolume(double volume);
    std::future<void> ToggleMute();
    std::future<void> ToggleShuffle();
    std::future<void> CycleRepeatMode();
    std::future<void> Flush();

    void PostBackendEvent(BackendEvent event);
    std::shared_ptr<const PlaybackSnapshot> Snapshot() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};

} // namespace micatune::playback
