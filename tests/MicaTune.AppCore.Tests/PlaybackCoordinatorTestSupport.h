// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "micatune/appcore/clock.h"
#include "micatune/appcore/config_store.h"
#include "micatune/playback/backend.h"
#include "micatune/playback/executor.h"
#include "micatune/playback/types.h"

namespace MicaTune::AppCore::Tests {

class ManualPlaybackExecutor final
    : public micatune::playback::IPlaybackExecutor {
public:
    void Post(std::function<void()> task) override {
        if (!task) {
            return;
        }

        std::lock_guard lock(_mutex);
        if (_stopping) {
            return;
        }

        _tasks.push_back(std::move(task));
    }

    void FinishAndJoin() override {
        {
            std::lock_guard lock(_mutex);
            _stopping = true;
        }
        RunAll();
    }

    void RunAll() {
        for (;;) {
            std::function<void()> task;
            {
                std::lock_guard lock(_mutex);
                if (_tasks.empty()) {
                    return;
                }

                task = std::move(_tasks.front());
                _tasks.pop_front();
            }

            task();
        }
    }

    [[nodiscard]] std::size_t PendingCount() const {
        std::lock_guard lock(_mutex);
        return _tasks.size();
    }

private:
    mutable std::mutex _mutex;
    std::deque<std::function<void()>> _tasks;
    bool _stopping = false;
};

class ManualClock final : public micatune::appcore::IClock {
public:
    [[nodiscard]] TimePoint Now() const noexcept override {
        return _now;
    }

    void Advance(std::chrono::steady_clock::duration delta) {
        _now += delta;
    }

private:
    TimePoint _now{
        std::chrono::steady_clock::time_point{
            std::chrono::seconds{1000}}};
};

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

    void SetEventCallback(EventCallback callback) override {
        _event_callback = std::move(callback);
    }

    SourceLoadResult LoadSource(
        const TrackData& track,
        std::uint64_t source_version) override {
        LoadSourceCalls.push_back(track);
        SetSourceVersions.push_back(source_version);
        _latest_source_version = source_version;

        if (LoadFailure.has_value()) {
            return SourceLoadResult::Failed(*LoadFailure);
        }

        if (HoldSetSource) {
            _pending_source_requests.push_back(
                PendingSourceRequest{
                    track.file_path,
                    source_version});
        } else {
            static_cast<void>(
                TryApplySource(track.file_path, source_version));
        }

        return SourceLoadResult::Accepted();
    }

    bool TrySetPosition(PlaybackDuration position) override {
        PositionRequests.push_back(position);
        return TrySetPositionSucceeds;
    }

    void ClearSource() override {
        ++ClearSourceCalls;
        ++_latest_source_version;
        ActiveSourceVersion = 0;
        CurrentSourcePath.reset();
        _state = PlaybackBackendState::None;
    }

    void Play() override {
        ++PlayCalls;
        SetPlaybackState(PlaybackBackendState::Playing);
    }

    void Pause() override {
        ++PauseCalls;
        SetPlaybackState(PlaybackBackendState::Paused);
    }

    void SetVolume(double volume) override {
        Volume = volume;
    }

    void SetMuted(bool is_muted) override {
        IsMuted = is_muted;
    }

    void UpdateMetadata(const TrackData& track) override {
        MetadataUpdates.push_back(track);
    }

    void UpdateTransportStatus(bool is_playing) override {
        TransportStatusUpdates.push_back(is_playing);
    }

    PlaybackBackendState State() const noexcept override {
        return _state;
    }

    void Dispose() override {
        ++DisposeCalls;
        ++_latest_source_version;
        ActiveSourceVersion = 0;
        CurrentSourcePath.reset();
    }

    void CompletePendingSource(
        std::size_t index,
        std::optional<std::string> failure = std::nullopt) {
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

    [[nodiscard]] std::size_t PendingSourceCount() const noexcept {
        return _pending_source_requests.size();
    }

    [[nodiscard]] std::uint64_t PendingSourceVersion(
        std::size_t index) const noexcept {
        return _pending_source_requests[index].source_version;
    }

    void RaiseMediaOpened() {
        if (_event_callback) {
            _event_callback(micatune::playback::MediaOpenedEvent{
                ActiveSourceVersion,
                Duration});
        }
    }

    void RaiseMediaOpenedForVersion(std::uint64_t source_version) {
        if (_event_callback) {
            _event_callback(micatune::playback::MediaOpenedEvent{
                source_version,
                Duration});
        }
    }

    void RaiseMediaEnded() {
        if (_event_callback) {
            _event_callback(micatune::playback::MediaEndedEvent{});
        }
    }

    void RaiseSourceLoadFailed(
        std::uint64_t source_version,
        std::string message) {
        if (_event_callback) {
            _event_callback(
                micatune::playback::SourceLoadFailedEvent{
                    source_version,
                    std::move(message)});
        }
    }

    void RaisePosition(PlaybackDuration position) {
        if (_event_callback) {
            _event_callback(
                micatune::playback::PositionChangedEvent{position});
        }
    }

    void RaiseDuration(PlaybackDuration duration) {
        if (_event_callback) {
            _event_callback(
                micatune::playback::DurationChangedEvent{duration});
        }
    }

    std::vector<TrackData> LoadSourceCalls;
    std::vector<std::uint64_t> SetSourceVersions;
    std::vector<PlaybackDuration> PositionRequests;
    std::vector<TrackData> MetadataUpdates;
    std::vector<bool> TransportStatusUpdates;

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

    void SetPlaybackState(PlaybackBackendState state) {
        if (_state == state) {
            return;
        }

        _state = state;
        if (_event_callback) {
            _event_callback(
                micatune::playback::PlaybackStateChangedEvent{
                    state});
        }
    }

    bool TryApplySource(
        const FilePath& file_path,
        std::uint64_t source_version) {
        if (source_version != _latest_source_version) {
            return false;
        }

        CurrentSourcePath = file_path;
        ActiveSourceVersion = source_version;
        return true;
    }

    EventCallback _event_callback;
    std::vector<PendingSourceRequest> _pending_source_requests;
    PlaybackBackendState _state = PlaybackBackendState::None;
    std::uint64_t _latest_source_version = 0;
};

class FailingConfigStore final
    : public micatune::appcore::IConfigStore {
public:
    using ResultOptional =
        micatune::runtime::Result<std::optional<std::string>>;
    using ResultVoid = micatune::runtime::Result<void>;

    ResultOptional ReadAllBytes(
        std::string_view key) override {
        const std::string name(key);
        if (FailReads.contains(name)) {
            return ResultOptional::Failure(
                micatune::runtime::ErrorCode::Io,
                "injected read failure");
        }

        const auto found = Files.find(name);
        if (found == Files.end()) {
            return ResultOptional::Success(std::nullopt);
        }

        return ResultOptional::Success(found->second);
    }

    ResultVoid WriteBytesAtomic(
        std::string_view key,
        std::string_view bytes) override {
        const std::string name(key);
        ++WriteAttempts;
        ++WriteAttemptsByKey[name];
        if (FailWrites.contains(name)) {
            return ResultVoid::Failure(
                micatune::runtime::ErrorCode::Io,
                "injected write failure");
        }

        Files[name] = std::string(bytes);
        ++Writes;
        ++SuccessfulWritesByKey[name];
        return ResultVoid::Success();
    }

    [[nodiscard]] int AttemptsFor(std::string_view key) const {
        const auto found = WriteAttemptsByKey.find(std::string(key));
        return found == WriteAttemptsByKey.end()
            ? 0
            : found->second;
    }

    [[nodiscard]] int SuccessfulWritesFor(
        std::string_view key) const {
        const auto found =
            SuccessfulWritesByKey.find(std::string(key));
        return found == SuccessfulWritesByKey.end()
            ? 0
            : found->second;
    }

    std::map<std::string, std::string> Files;
    std::set<std::string> FailReads;
    std::set<std::string> FailWrites;
    std::map<std::string, int> WriteAttemptsByKey;
    std::map<std::string, int> SuccessfulWritesByKey;
    int Writes = 0;
    int WriteAttempts = 0;
};

inline micatune::playback::TrackData MakeTrack(
    std::uint64_t id,
    std::string name) {
    const std::string file_name = name + ".wav";
    return micatune::playback::TrackData{
        micatune::playback::TrackId{id},
        micatune::playback::RootId{0},
        micatune::playback::RelativePath{file_name},
        micatune::playback::FilePath{
            "C:\\Music\\" + file_name},
        name,
        file_name,
        "WAV"};
}

inline micatune::playback::PlaybackDuration DurationFromSeconds(
    double seconds) {
    constexpr double ticks_per_second = 10'000'000.0;
    return micatune::playback::PlaybackDuration{
        static_cast<std::int64_t>(
            seconds * ticks_per_second)};
}

} // namespace MicaTune::AppCore::Tests
