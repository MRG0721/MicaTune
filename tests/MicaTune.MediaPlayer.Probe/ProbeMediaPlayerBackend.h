// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <vector>

#include "micatune/playback/backend.h"

namespace MicaTune::MediaPlayer::Probe {

class ProbeMediaPlayerBackend final
    : public micatune::playback::IPlaybackBackend {
public:
    using PlaybackBackendState =
        micatune::playback::PlaybackBackendState;
    using PlaybackDuration = micatune::playback::PlaybackDuration;
    using SourceLoadResult = micatune::playback::SourceLoadResult;
    using TrackData = micatune::playback::TrackData;

    struct Impl;

    struct Telemetry {
        std::uint64_t load_requests = 0;
        std::uint64_t load_accepted = 0;
        std::uint64_t load_immediate_failures = 0;
        std::uint64_t source_apply_count = 0;
        std::uint64_t stale_completion_count = 0;
        std::uint64_t cancel_request_count = 0;
        std::uint64_t cancel_observed_count = 0;
        std::uint64_t media_opened_forwarded = 0;
        std::uint64_t media_failed_forwarded = 0;
        std::uint64_t media_ended_forwarded = 0;
        std::uint64_t suppressed_event_count = 0;
        std::uint64_t events_after_dispose = 0;
        std::uint64_t async_completions_after_dispose = 0;
        std::uint64_t operation_error_count = 0;
        std::uint64_t metadata_update_count = 0;
        std::uint64_t transport_update_count = 0;
        std::uint64_t next_command_count = 0;
        std::uint64_t previous_command_count = 0;
        std::uint64_t next_handled_count = 0;
        std::uint64_t previous_handled_count = 0;
        std::uint64_t simulated_next_command_count = 0;
        std::uint64_t simulated_previous_command_count = 0;
        std::uint64_t latest_version = 0;
        std::uint64_t pending_version = 0;
        std::uint64_t active_version = 0;
        std::uint64_t last_applied_version = 0;
        std::uint64_t in_flight_loads = 0;
        bool source_pending = false;
        bool source_open = false;
        bool disposed = false;
        bool command_manager_enabled = false;
        bool next_behavior_always = false;
        bool previous_behavior_always = false;
        bool controls_enabled = false;
        bool controls_next_enabled = false;
        bool controls_previous_enabled = false;
        bool command_subscriptions_active = false;
    };

    ProbeMediaPlayerBackend();
    ~ProbeMediaPlayerBackend() override;

    ProbeMediaPlayerBackend(const ProbeMediaPlayerBackend&) = delete;
    ProbeMediaPlayerBackend& operator=(const ProbeMediaPlayerBackend&) = delete;

    void SetEventCallback(EventCallback callback) override;
    SourceLoadResult LoadSource(
        const TrackData& track,
        std::uint64_t source_version) override;
    bool TrySetPosition(PlaybackDuration position) override;
    void ClearSource() override;
    void Play() override;
    void Pause() override;
    void SetVolume(double volume) override;
    void SetMuted(bool is_muted) override;
    void UpdateMetadata(const TrackData& track) override;
    void UpdateTransportStatus(bool is_playing) override;
    PlaybackBackendState State() const noexcept override;
    void Dispose() override;

    void QueueLoadDelay(std::chrono::milliseconds delay);
    void SimulateNextCommandForProbe();
    void SimulatePreviousCommandForProbe();
    Telemetry GetTelemetry() const;
    std::vector<std::uint64_t> AppliedVersions() const;

private:
    std::shared_ptr<Impl> _impl;
};

} // namespace MicaTune::MediaPlayer::Probe
