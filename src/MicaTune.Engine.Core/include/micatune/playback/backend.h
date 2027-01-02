// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <variant>

#include "micatune/playback/types.h"

namespace micatune::playback {

struct SourceLoadResult {
    bool accepted = false;
    std::string error;

    static SourceLoadResult Accepted();
    static SourceLoadResult Failed(std::string message);
};

struct MediaOpenedEvent {
    std::uint64_t source_version = 0;
    PlaybackDuration duration{};
};

struct MediaEndedEvent {};

struct MediaFailedEvent {
    std::string message;
};

struct SourceLoadFailedEvent {
    std::uint64_t source_version = 0;
    std::string message;
};

struct PlaybackStateChangedEvent {
    PlaybackBackendState state = PlaybackBackendState::None;
};

struct PositionChangedEvent {
    PlaybackDuration position{};
};

struct DurationChangedEvent {
    PlaybackDuration duration{};
};

struct NextRequestedEvent {};

struct PreviousRequestedEvent {};

using BackendEvent = std::variant<
    MediaOpenedEvent,
    MediaEndedEvent,
    MediaFailedEvent,
    SourceLoadFailedEvent,
    PlaybackStateChangedEvent,
    PositionChangedEvent,
    DurationChangedEvent,
    NextRequestedEvent,
    PreviousRequestedEvent>;

class IPlaybackBackend {
public:
    using EventCallback = std::function<void(BackendEvent)>;

    virtual ~IPlaybackBackend() = default;

    virtual void SetEventCallback(EventCallback callback) = 0;
    virtual SourceLoadResult LoadSource(
        const TrackData& track,
        std::uint64_t source_version) = 0;
    virtual bool TrySetPosition(PlaybackDuration position) = 0;
    virtual void ClearSource() = 0;
    virtual void Play() = 0;
    virtual void Pause() = 0;
    virtual void SetVolume(double volume) = 0;
    virtual void SetMuted(bool is_muted) = 0;
    virtual void UpdateMetadata(const TrackData& track) = 0;
    virtual void UpdateTransportStatus(bool is_playing) = 0;
    virtual PlaybackBackendState State() const noexcept = 0;
    virtual void Dispose() = 0;
};

} // namespace micatune::playback
