// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "FakePlaybackBackend.h"

#include <utility>

namespace MicaTune::Engine::Core::Tests {

void FakePlaybackBackend::SetEventCallback(EventCallback callback) {
    _event_callback = std::move(callback);
}

FakePlaybackBackend::SourceLoadResult FakePlaybackBackend::LoadSource(
    const FakePlaybackBackend::TrackData& track,
    std::uint64_t source_version) {
    SetSourceCalls.push_back(track.file_path);
    SetSourceVersions.push_back(source_version);
    _latest_source_version = source_version;

    if (LoadFailure.has_value()) {
        return SourceLoadResult::Failed(*LoadFailure);
    }

    if (HoldSetSource) {
        _pending_source_requests.push_back(
            PendingSourceRequest{track.file_path, source_version});
    } else {
        static_cast<void>(TryApplySource(track.file_path, source_version));
    }

    return SourceLoadResult::Accepted();
}

bool FakePlaybackBackend::TrySetPosition(PlaybackDuration position) {
    PositionRequests.push_back(position);
    return TrySetPositionSucceeds;
}

void FakePlaybackBackend::ClearSource() {
    ++ClearSourceCalls;
    ++_latest_source_version;
    ActiveSourceVersion = 0;
    CurrentSourcePath.reset();
    _state = PlaybackBackendState::None;
}

void FakePlaybackBackend::Play() {
    ++PlayCalls;
    SetPlaybackState(PlaybackBackendState::Playing);
}

void FakePlaybackBackend::Pause() {
    ++PauseCalls;
    SetPlaybackState(PlaybackBackendState::Paused);
}

void FakePlaybackBackend::SetVolume(double volume) {
    Volume = volume;
}

void FakePlaybackBackend::SetMuted(bool is_muted) {
    IsMuted = is_muted;
}

void FakePlaybackBackend::UpdateMetadata(const TrackData& track) {
    MetadataUpdates.push_back(track);
}

void FakePlaybackBackend::UpdateTransportStatus(bool is_playing) {
    TransportStatusUpdates.push_back(is_playing);
}

FakePlaybackBackend::PlaybackBackendState
FakePlaybackBackend::State() const noexcept {
    return _state;
}

void FakePlaybackBackend::Dispose() {
    ++DisposeCalls;
    ++_latest_source_version;
    ActiveSourceVersion = 0;
}

void FakePlaybackBackend::CompletePendingSource(
    std::size_t index,
    std::optional<std::string> failure) {
    if (index >= _pending_source_requests.size()) {
        return;
    }

    if (failure.has_value()) {
        if (_event_callback) {
            _event_callback(
                micatune::playback::SourceLoadFailedEvent{
                    _pending_source_requests[index].source_version,
                    *failure});
        }
        return;
    }

    static_cast<void>(TryApplySource(
        _pending_source_requests[index].file_path,
        _pending_source_requests[index].source_version));
}

void FakePlaybackBackend::RaiseMediaOpened() {
    if (_event_callback) {
        _event_callback(micatune::playback::MediaOpenedEvent{
            ActiveSourceVersion,
            Duration});
    }
}

void FakePlaybackBackend::RaiseMediaOpenedForVersion(
    std::uint64_t source_version) {
    if (_event_callback) {
        _event_callback(micatune::playback::MediaOpenedEvent{
            source_version,
            Duration});
    }
}

void FakePlaybackBackend::RaiseMediaEnded() {
    if (_event_callback) {
        _event_callback(micatune::playback::MediaEndedEvent{});
    }
}

void FakePlaybackBackend::RaiseMediaFailed(std::string message) {
    if (_event_callback) {
        _event_callback(
            micatune::playback::MediaFailedEvent{std::move(message)});
    }
}

void FakePlaybackBackend::RaiseSourceLoadFailed(
    std::uint64_t source_version,
    std::string message) {
    if (_event_callback) {
        _event_callback(micatune::playback::SourceLoadFailedEvent{
            source_version,
            std::move(message)});
    }
}

void FakePlaybackBackend::RaisePlaybackState(
    PlaybackBackendState state) {
    _state = state;
    if (_event_callback) {
        _event_callback(
            micatune::playback::PlaybackStateChangedEvent{state});
    }
}

void FakePlaybackBackend::RaisePosition(PlaybackDuration position) {
    if (_event_callback) {
        _event_callback(
            micatune::playback::PositionChangedEvent{position});
    }
}

void FakePlaybackBackend::RaiseDuration(PlaybackDuration duration) {
    if (_event_callback) {
        _event_callback(
            micatune::playback::DurationChangedEvent{duration});
    }
}

void FakePlaybackBackend::RequestNext() {
    if (_event_callback) {
        _event_callback(micatune::playback::NextRequestedEvent{});
    }
}

void FakePlaybackBackend::RequestPrevious() {
    if (_event_callback) {
        _event_callback(micatune::playback::PreviousRequestedEvent{});
    }
}

void FakePlaybackBackend::SetPlaybackState(
    PlaybackBackendState state) {
    if (_state == state) {
        return;
    }

    _state = state;
    if (_event_callback) {
        _event_callback(
            micatune::playback::PlaybackStateChangedEvent{state});
    }
}

bool FakePlaybackBackend::TryApplySource(
    const std::string& file_path,
    std::uint64_t source_version) {
    if (source_version != _latest_source_version) {
        return false;
    }

    CurrentSourcePath = file_path;
    ActiveSourceVersion = source_version;
    return true;
}

} // namespace MicaTune::Engine::Core::Tests
