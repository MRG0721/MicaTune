// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "micatune/playback/backend.h"

namespace MicaTune::Engine::Core::Tests {

class FakePlaybackBackend final
    : public micatune::playback::IPlaybackBackend {
public:
    using PlaybackDuration = micatune::playback::PlaybackDuration;
    using PlaybackBackendState =
        micatune::playback::PlaybackBackendState;
    using BackendEvent = micatune::playback::BackendEvent;
    using SourceLoadResult = micatune::playback::SourceLoadResult;
    using TrackData = micatune::playback::TrackData;
    using FilePath = micatune::playback::FilePath;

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

    void CompletePendingSource(
        std::size_t index,
        std::optional<std::string> failure = std::nullopt);
    void RaiseMediaOpened();
    void RaiseMediaOpenedForVersion(std::uint64_t source_version);
    void RaiseMediaEnded();
    void RaiseMediaFailed(std::string message);
    void RaiseSourceLoadFailed(
        std::uint64_t source_version,
        std::string message);
    void RaisePlaybackState(PlaybackBackendState state);
    void RaisePosition(PlaybackDuration position);
    void RaiseDuration(PlaybackDuration duration);
    void RequestNext();
    void RequestPrevious();

    std::vector<FilePath> SetSourceCalls;
    std::vector<std::uint64_t> SetSourceVersions;
    std::vector<PlaybackDuration> PositionRequests;
    std::vector<TrackData> MetadataUpdates;
    std::vector<bool> TransportStatusUpdates;
    std::size_t PendingSourceCount() const noexcept {
        return _pending_source_requests.size();
    }

    std::optional<std::string> LoadFailure;
    bool HoldSetSource = false;
    bool TrySetPositionSucceeds = true;
    std::optional<FilePath> CurrentSourcePath;
    std::uint64_t ActiveSourceVersion = 0;
    PlaybackDuration Duration{};
    double Volume = 0.0;
    bool IsMuted = false;
    int PlayCalls = 0;
    int PauseCalls = 0;
    int ClearSourceCalls = 0;
    int DisposeCalls = 0;

private:
    struct PendingSourceRequest {
        FilePath file_path;
        std::uint64_t source_version = 0;
    };

    void SetPlaybackState(PlaybackBackendState state);
    bool TryApplySource(
        const FilePath& file_path,
        std::uint64_t source_version);

    EventCallback _event_callback;
    std::vector<PendingSourceRequest> _pending_source_requests;
    PlaybackBackendState _state = PlaybackBackendState::None;
    std::uint64_t _latest_source_version = 0;
};

} // namespace MicaTune::Engine::Core::Tests
