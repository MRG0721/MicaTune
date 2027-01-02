// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "micatune/playback/engine.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <mutex>
#include <random>
#include <stdexcept>
#include <type_traits>
#include <unordered_set>
#include <utility>

namespace micatune::playback {

SourceLoadResult SourceLoadResult::Accepted() {
    return SourceLoadResult{true, {}};
}

SourceLoadResult SourceLoadResult::Failed(std::string message) {
    return SourceLoadResult{false, std::move(message)};
}

namespace {

using CommandResult =
    std::variant<std::monostate, bool, PlaybackSelectionResult>;

struct SetQueueCommand {
    std::vector<TrackData> tracks;
};

struct ClearQueueCommand {};

struct SelectTrackCommand {
    TrackData track;
    bool autoplay = false;
    PlaybackDuration start_at{};
};

struct TogglePlayPauseCommand {};

struct PlayAllCommand {};

struct NextCommand {};

struct PreviousCommand {};

struct SeekToFractionCommand {
    double fraction = 0.0;
};

struct SeekByCommand {
    PlaybackDuration delta{};
};

struct SetVolumeCommand {
    double volume = 0.0;
};

struct ToggleMuteCommand {};

struct ToggleShuffleCommand {};

struct CycleRepeatModeCommand {};

using CommandPayload = std::variant<
    SetQueueCommand,
    ClearQueueCommand,
    SelectTrackCommand,
    TogglePlayPauseCommand,
    PlayAllCommand,
    NextCommand,
    PreviousCommand,
    SeekToFractionCommand,
    SeekByCommand,
    SetVolumeCommand,
    ToggleMuteCommand,
    ToggleShuffleCommand,
    CycleRepeatModeCommand>;

struct CommandWork {
    CommandPayload payload;
};

struct BackendWork {
    BackendEvent event;
};

struct FlushWork {};

struct ShutdownWork {};

using WorkPayload =
    std::variant<CommandWork, BackendWork, FlushWork, ShutdownWork>;

using Completion = std::function<void(CommandResult)>;

struct WorkItem {
    WorkPayload payload;
    Completion completion;
};

class StandardRandomSource final : public IRandomSource {
public:
    StandardRandomSource()
        : _generator(std::random_device{}()) {}

    std::size_t NextIndex(std::size_t upper_bound) override {
        if (upper_bound == 0) {
            throw std::out_of_range(
                "Random upper bound must be greater than zero.");
        }

        std::uniform_int_distribution<std::size_t> distribution(
            0,
            upper_bound - 1);
        return distribution(_generator);
    }

private:
    std::mt19937_64 _generator;
};

double ClampVolume(double value) {
    if (!std::isfinite(value)) {
        return 0.0;
    }

    return std::clamp(value, 0.0, 1.0);
}

bool IsValidDuration(PlaybackDuration duration) {
    return duration > zero_duration && duration != PlaybackDuration::max();
}

bool SameId(const TrackData& track, const std::optional<TrackData>& other) {
    return other.has_value() && track.id == other->id;
}

} // namespace

struct PlaybackEngine::Impl {
    Impl(
        std::shared_ptr<IPlaybackBackend> backend,
        PlaybackOptions options,
        std::shared_ptr<IPlaybackExecutor> executor)
        : _backend(std::move(backend)),
          _options(std::move(options)),
          _executor(
              executor
                  ? std::move(executor)
                  : std::make_shared<SerialPlaybackExecutor>()),
          _random(
              _options.random_source
                  ? std::move(_options.random_source)
                  : std::make_shared<StandardRandomSource>()),
          _volume(ClampVolume(_options.volume)),
          _is_muted(_options.is_muted),
          _shuffle(_options.shuffle),
          _repeat_mode(_options.repeat_mode) {
        if (!_backend) {
            throw std::invalid_argument("Playback backend must not be null.");
        }

        _published_tracks =
            std::make_shared<const std::vector<TrackData>>();
        _backend->SetVolume(_volume);
        _backend->SetMuted(_is_muted);
        _backend->SetEventCallback([this](BackendEvent event) {
            PostBackendEvent(std::move(event));
        });
        PublishSnapshot();
    }

    ~Impl() {
        Shutdown();
    }

    std::future<void> SetQueue(std::vector<TrackData> tracks) {
        return SubmitCommand<void>(
            SetQueueCommand{std::move(tracks)});
    }

    std::future<void> ClearQueue() {
        return SubmitCommand<void>(ClearQueueCommand{});
    }

    std::future<PlaybackSelectionResult> SelectTrack(
        TrackData track,
        bool autoplay,
        PlaybackDuration start_at) {
        return SubmitCommand<PlaybackSelectionResult>(
            SelectTrackCommand{
                std::move(track),
                autoplay,
                start_at});
    }

    std::future<void> TogglePlayPause() {
        return SubmitCommand<void>(TogglePlayPauseCommand{});
    }

    std::future<void> PlayAll() {
        return SubmitCommand<void>(PlayAllCommand{});
    }

    std::future<bool> Next() {
        return SubmitCommand<bool>(NextCommand{});
    }

    std::future<void> Previous() {
        return SubmitCommand<void>(PreviousCommand{});
    }

    std::future<bool> SeekToFraction(double fraction) {
        return SubmitCommand<bool>(
            SeekToFractionCommand{fraction});
    }

    std::future<bool> SeekBy(PlaybackDuration delta) {
        return SubmitCommand<bool>(SeekByCommand{delta});
    }

    std::future<void> SetVolume(double volume) {
        return SubmitCommand<void>(SetVolumeCommand{volume});
    }

    std::future<void> ToggleMute() {
        return SubmitCommand<void>(ToggleMuteCommand{});
    }

    std::future<void> ToggleShuffle() {
        return SubmitCommand<void>(ToggleShuffleCommand{});
    }

    std::future<void> CycleRepeatMode() {
        return SubmitCommand<void>(CycleRepeatModeCommand{});
    }

    std::future<void> Flush() {
        auto promise = std::make_shared<std::promise<void>>();
        auto future = promise->get_future();
        EnqueueWork(
            FlushWork{},
            [promise](CommandResult&&) {
                promise->set_value();
            });
        return future;
    }

    void PostBackendEvent(BackendEvent event) {
        {
            std::lock_guard lock(_mailbox_mutex);
            if (_shutting_down || _disposed) {
                return;
            }
        }

        EnqueueWork(BackendWork{std::move(event)}, {});
    }

    std::shared_ptr<const PlaybackSnapshot> Snapshot() const noexcept {
        return _snapshot.load(std::memory_order_acquire);
    }

    void Shutdown() {
        {
            std::lock_guard lock(_mailbox_mutex);
            if (_shutting_down) {
                return;
            }

            _shutting_down = true;
        }

        auto promise = std::make_shared<std::promise<void>>();
        auto completion = promise->get_future();
        {
            std::lock_guard lock(_mailbox_mutex);
            _work.push_back(WorkItem{
                ShutdownWork{},
                [promise](CommandResult&&) {
                    promise->set_value();
                }});
            _drain_scheduled = true;
        }

        _executor->Post([this] { Drain(); });
        _executor->FinishAndJoin();
        completion.get();
    }

    template <typename Result>
    std::future<Result> SubmitCommand(CommandPayload payload) {
        auto promise = std::make_shared<std::promise<Result>>();
        auto future = promise->get_future();
        EnqueueWork(
            CommandWork{std::move(payload)},
            [promise](CommandResult&& result) {
                if constexpr (std::is_same_v<Result, void>) {
                    static_cast<void>(result);
                    promise->set_value();
                } else {
                    promise->set_value(
                        std::get<Result>(std::move(result)));
                }
            });
        return future;
    }

    void EnqueueWork(WorkPayload payload, Completion completion) {
        bool schedule_drain = false;
        {
            std::lock_guard lock(_mailbox_mutex);
            if (_shutting_down || _disposed) {
                return;
            }

            if (!TryCoalesceLocked(payload)) {
                _work.push_back(
                    WorkItem{std::move(payload), std::move(completion)});
            }

            if (!_drain_scheduled) {
                _drain_scheduled = true;
                schedule_drain = true;
            }
        }

        if (schedule_drain) {
            _executor->Post([this] { Drain(); });
        }
    }

    bool TryCoalesceLocked(const WorkPayload& payload) {
        if (_work.empty()) {
            return false;
        }

        const auto* incoming = std::get_if<BackendWork>(&payload);
        auto* queued = std::get_if<BackendWork>(&_work.back().payload);
        if (incoming == nullptr || queued == nullptr) {
            return false;
        }

        if (const auto* position =
                std::get_if<PositionChangedEvent>(&incoming->event);
            position != nullptr) {
            if (auto* queued_position =
                    std::get_if<PositionChangedEvent>(&queued->event);
                queued_position != nullptr) {
                queued_position->position = position->position;
                return true;
            }
        }

        if (const auto* duration =
                std::get_if<DurationChangedEvent>(&incoming->event);
            duration != nullptr) {
            if (auto* queued_duration =
                    std::get_if<DurationChangedEvent>(&queued->event);
                queued_duration != nullptr) {
                queued_duration->duration = duration->duration;
                return true;
            }
        }

        return false;
    }

    void Drain() {
        for (;;) {
            WorkItem item;
            {
                std::lock_guard lock(_mailbox_mutex);
                if (_work.empty()) {
                    _drain_scheduled = false;
                    return;
                }

                item = std::move(_work.front());
                _work.pop_front();
            }

            ProcessWork(std::move(item));
        }
    }

    void ProcessWork(WorkItem item) {
        _pending_events.clear();
        CommandResult result = std::monostate{};

        if (auto* command = std::get_if<CommandWork>(&item.payload)) {
            result = ExecuteCommand(std::move(command->payload));
        } else if (auto* backend =
                       std::get_if<BackendWork>(&item.payload)) {
            HandleBackendEvent(std::move(backend->event));
        } else if (std::holds_alternative<ShutdownWork>(item.payload)) {
            DisposeBackend();
        }

        PublishSnapshot();
        if (_options.event_callback && !_pending_events.empty()) {
            auto events = std::move(_pending_events);
            _pending_events.clear();
            for (const auto& event : events) {
                try {
                    _options.event_callback(event);
                } catch (...) {
                    // Callback failures must not break the playback actor.
                }
            }
        }

        if (item.completion) {
            item.completion(std::move(result));
        }
    }

    CommandResult ExecuteCommand(CommandPayload payload) {
        return std::visit(
            [this](auto&& command) -> CommandResult {
                using Command = std::decay_t<decltype(command)>;
                if constexpr (std::is_same_v<Command, SetQueueCommand>) {
                    SetQueueCore(std::move(command.tracks));
                    return std::monostate{};
                } else if constexpr (std::is_same_v<Command, ClearQueueCommand>) {
                    ClearQueueCore();
                    return std::monostate{};
                } else if constexpr (std::is_same_v<Command, SelectTrackCommand>) {
                    return SelectTrackCore(
                        std::move(command.track),
                        command.autoplay,
                        command.start_at);
                } else if constexpr (
                    std::is_same_v<Command, TogglePlayPauseCommand>) {
                    TogglePlayPauseCore();
                    return std::monostate{};
                } else if constexpr (std::is_same_v<Command, PlayAllCommand>) {
                    PlayAllCore();
                    return std::monostate{};
                } else if constexpr (std::is_same_v<Command, NextCommand>) {
                    return NextCore();
                } else if constexpr (std::is_same_v<Command, PreviousCommand>) {
                    PreviousCore();
                    return std::monostate{};
                } else if constexpr (
                    std::is_same_v<Command, SeekToFractionCommand>) {
                    return SeekToFractionCore(command.fraction);
                } else if constexpr (std::is_same_v<Command, SeekByCommand>) {
                    return SeekByCore(command.delta);
                } else if constexpr (std::is_same_v<Command, SetVolumeCommand>) {
                    SetVolumeCore(command.volume);
                    return std::monostate{};
                } else if constexpr (
                    std::is_same_v<Command, ToggleMuteCommand>) {
                    ToggleMuteCore();
                    return std::monostate{};
                } else if constexpr (
                    std::is_same_v<Command, ToggleShuffleCommand>) {
                    ToggleShuffleCore();
                    return std::monostate{};
                } else {
                    CycleRepeatModeCore();
                    return std::monostate{};
                }
            },
            std::move(payload));
    }

    void HandleBackendEvent(BackendEvent event) {
        if (_disposed) {
            return;
        }

        std::visit(
            [this](auto&& backend_event) {
                using Event = std::decay_t<decltype(backend_event)>;
                if constexpr (std::is_same_v<Event, MediaOpenedEvent>) {
                    OnMediaOpened(
                        backend_event.source_version,
                        backend_event.duration);
                } else if constexpr (std::is_same_v<Event, MediaEndedEvent>) {
                    OnMediaEnded();
                } else if constexpr (std::is_same_v<Event, MediaFailedEvent>) {
                    OnMediaFailed(backend_event.message);
                } else if constexpr (
                    std::is_same_v<Event, SourceLoadFailedEvent>) {
                    OnSourceLoadFailed(
                        backend_event.source_version,
                        backend_event.message);
                } else if constexpr (
                    std::is_same_v<Event, PlaybackStateChangedEvent>) {
                    OnPlaybackStateChanged(backend_event.state);
                } else if constexpr (
                    std::is_same_v<Event, PositionChangedEvent>) {
                    OnPositionChanged(backend_event.position);
                } else if constexpr (
                    std::is_same_v<Event, DurationChangedEvent>) {
                    OnDurationChanged(backend_event.duration);
                } else if constexpr (
                    std::is_same_v<Event, NextRequestedEvent>) {
                    static_cast<void>(NextCore());
                } else {
                    PreviousCore();
                }
            },
            std::move(event));
    }

    void SetQueueCore(std::vector<TrackData> tracks) {
        _tracks = std::move(tracks);
        _published_tracks =
            std::make_shared<const std::vector<TrackData>>(_tracks);

        std::unordered_set<std::string> valid_ids;
        valid_ids.reserve(_tracks.size());
        for (const auto& track : _tracks) {
            valid_ids.insert(track.id);
        }

        std::erase_if(_shuffle_history, [&valid_ids](const std::string& id) {
            return !valid_ids.contains(id);
        });

        if (_current_track.has_value()
            && !valid_ids.contains(_current_track->id)) {
            StopAndClearSourceCore();
            Emit(StateChangedEvent{});
        }
    }

    void ClearQueueCore() {
        _tracks.clear();
        _shuffle_history.clear();
        _published_tracks =
            std::make_shared<const std::vector<TrackData>>();
        StopAndClearSourceCore();
        Emit(StateChangedEvent{});
    }

    PlaybackSelectionResult SelectTrackCore(
        TrackData track,
        bool autoplay,
        PlaybackDuration start_at) {
        if (_disposed) {
            return PlaybackSelectionResult::Superseded;
        }

        const auto queue_track = std::find_if(
            _tracks.begin(),
            _tracks.end(),
            [&track](const TrackData& item) {
                return item.id == track.id;
            });
        if (queue_track == _tracks.end()) {
            return PlaybackSelectionResult::NotInQueue;
        }

        auto target_start =
            start_at < zero_duration ? zero_duration : start_at;
        if (_current_track.has_value()
            && _current_track->id == queue_track->id
            && _source_track_id == queue_track->id) {
            _pending_autoplay = false;
            auto target = target_start;
            if (_duration > zero_duration && target > _duration) {
                target = _duration;
            }

            SetPlaybackPosition(target);
            if (autoplay) {
                _backend->Play();
            }

            Emit(StateSaveRequestedEvent{});
            Emit(StateChangedEvent{});
            return PlaybackSelectionResult::ReopenedSameTrack;
        }

        ++_load_version;
        _backend->Pause();
        _current_track = *queue_track;
        _source_track_id.reset();
        _pending_track_id = queue_track->id;
        _pending_autoplay = autoplay;
        _pending_seek = target_start;
        _has_pending_seek =
            target_start > zero_duration || !autoplay;
        _position = zero_duration;
        _duration = zero_duration;
        _is_playing = false;
        _is_busy = true;
        Emit(StateSaveRequestedEvent{});
        Emit(StateChangedEvent{});

        const auto load_result =
            _backend->LoadSource(*queue_track, _load_version);
        if (!load_result.accepted) {
            FailPendingLoad(*queue_track, load_result.error);
            return PlaybackSelectionResult::LoadFailed;
        }

        return PlaybackSelectionResult::LoadStarted;
    }

    void TogglePlayPauseCore() {
        if (_tracks.empty()) {
            return;
        }

        if (!_current_track.has_value()) {
            static_cast<void>(SelectTrackCore(
                _tracks.front(),
                true,
                zero_duration));
            return;
        }

        if (_source_track_id != _current_track->id) {
            if (_is_busy) {
                _pending_autoplay = true;
                Emit(StateChangedEvent{});
            } else {
                static_cast<void>(SelectTrackCore(
                    *_current_track,
                    true,
                    _pending_seek));
            }

            return;
        }

        if (_backend->State() == PlaybackBackendState::Playing) {
            _backend->Pause();
            return;
        }

        if (_duration > zero_duration
            && _position
                >= _duration
                    - std::chrono::duration_cast<PlaybackDuration>(
                        std::chrono::milliseconds(100))) {
            SetPlaybackPosition(zero_duration);
        }

        _backend->Play();
    }

    void PlayAllCore() {
        if (_tracks.empty()) {
            return;
        }

        static_cast<void>(SelectTrackCore(
            _tracks.front(),
            true,
            zero_duration));
    }

    bool NextCore() {
        if (_tracks.empty()) {
            return false;
        }

        if (!_current_track.has_value()) {
            static_cast<void>(SelectTrackCore(
                _tracks.front(),
                true,
                zero_duration));
            return true;
        }

        const auto next_id = GetAdjacentTrackId(1);
        if (!next_id.has_value()) {
            return false;
        }

        if (_shuffle) {
            _shuffle_history.insert(_current_track->id);
        }

        const auto next_track = std::find_if(
            _tracks.begin(),
            _tracks.end(),
            [&next_id](const TrackData& track) {
                return track.id == *next_id;
            });
        static_cast<void>(SelectTrackCore(
            *next_track,
            true,
            zero_duration));
        return true;
    }

    void PreviousCore() {
        if (_tracks.empty() || !_current_track.has_value()) {
            return;
        }

        const auto threshold =
            std::chrono::duration_cast<PlaybackDuration>(
                std::chrono::seconds(3));
        if (_position > threshold) {
            SetPlaybackPosition(zero_duration);
            Emit(StateSaveRequestedEvent{});
            Emit(StateChangedEvent{});
            return;
        }

        const auto previous_id = GetAdjacentTrackId(-1);
        if (!previous_id.has_value()) {
            SetPlaybackPosition(zero_duration);
            Emit(StateChangedEvent{});
            return;
        }

        _shuffle_history.erase(*previous_id);
        const auto previous_track = std::find_if(
            _tracks.begin(),
            _tracks.end(),
            [&previous_id](const TrackData& track) {
                return track.id == *previous_id;
            });
        static_cast<void>(SelectTrackCore(
            *previous_track,
            true,
            zero_duration));
    }

    bool SeekToFractionCore(double fraction) {
        if (_duration <= zero_duration
            || !_current_track.has_value()
            || _source_track_id != _current_track->id) {
            return false;
        }

        const auto clamped = std::clamp(fraction, 0.0, 1.0);
        const auto target = PlaybackDuration{
            static_cast<std::int64_t>(
                static_cast<double>(_duration.count()) * clamped)};
        SetPlaybackPosition(target);
        Emit(StateChangedEvent{});
        return true;
    }

    bool SeekByCore(PlaybackDuration delta) {
        if (_duration <= zero_duration) {
            return false;
        }

        auto target = _position + delta;
        if (target < zero_duration) {
            target = zero_duration;
        } else if (target > _duration) {
            target = _duration;
        }

        SetPlaybackPosition(target);
        Emit(StateChangedEvent{});
        return true;
    }

    void SetVolumeCore(double volume) {
        _volume = ClampVolume(volume);
        _is_muted = false;
        _backend->SetVolume(_volume);
        _backend->SetMuted(false);
        Emit(StateChangedEvent{});
    }

    void ToggleMuteCore() {
        _is_muted = !_is_muted;
        _backend->SetMuted(_is_muted);
        Emit(StateChangedEvent{});
    }

    void ToggleShuffleCore() {
        _shuffle = !_shuffle;
        _shuffle_history.clear();
        Emit(StateChangedEvent{});
    }

    void CycleRepeatModeCore() {
        _repeat_mode = NextRepeatMode();
        Emit(StateChangedEvent{});
    }

    RepeatMode NextRepeatMode() const {
        switch (_repeat_mode) {
        case RepeatMode::All:
            return RepeatMode::One;
        case RepeatMode::One:
            return RepeatMode::Off;
        default:
            return RepeatMode::All;
        }
    }

    void OnMediaOpened(
        std::uint64_t version,
        PlaybackDuration duration) {
        if (version != _load_version
            || !_current_track.has_value()
            || _pending_track_id != _current_track->id) {
            return;
        }

        _source_track_id = _current_track->id;
        _pending_track_id.reset();
        _is_busy = false;
        _duration = IsValidDuration(duration)
            ? duration
            : zero_duration;
        _backend->UpdateMetadata(*_current_track);

        if (_has_pending_seek) {
            auto target = _pending_seek;
            if (_duration > zero_duration && target >= _duration) {
                const auto margin =
                    std::chrono::duration_cast<PlaybackDuration>(
                        std::chrono::milliseconds(50));
                target = PlaybackDuration{
                    std::max<std::int64_t>(
                        0,
                        _duration.count() - margin.count())};
            }

            SetPlaybackPosition(target);
            _has_pending_seek = false;
        }

        if (_pending_autoplay) {
            _pending_autoplay = false;
            _backend->Play();
        }

        Emit(TrackOpenedEvent{*_current_track, _duration});
        Emit(StateChangedEvent{});
    }

    void OnMediaEnded() {
        if (_disposed || _handling_media_ended || !_current_track.has_value()) {
            return;
        }

        _handling_media_ended = true;
        struct Guard {
            bool& value;
            ~Guard() {
                value = false;
            }
        } guard{_handling_media_ended};

        if (_repeat_mode == RepeatMode::One) {
            SetPlaybackPosition(zero_duration);
            _backend->Play();
            Emit(StateChangedEvent{});
            return;
        }

        const auto next_id = GetAdjacentTrackId(1);
        if (next_id.has_value()) {
            if (_shuffle) {
                _shuffle_history.insert(_current_track->id);
            }

            const auto next_track = std::find_if(
                _tracks.begin(),
                _tracks.end(),
                [&next_id](const TrackData& track) {
                    return track.id == *next_id;
                });
            static_cast<void>(SelectTrackCore(
                *next_track,
                true,
                zero_duration));
            return;
        }

        SetPlaybackPosition(zero_duration);
        _is_playing = false;
        _backend->UpdateTransportStatus(false);
        Emit(StateSaveRequestedEvent{});
        Emit(StateChangedEvent{});
    }

    void OnMediaFailed(const std::string& message) {
        if (_disposed) {
            return;
        }

        _is_playing = false;
        _is_busy = false;
        _pending_autoplay = false;
        _has_pending_seek = false;
        Emit(PlaybackFailedEvent{message, _current_track});
        Emit(StateChangedEvent{});
    }

    void OnSourceLoadFailed(
        std::uint64_t version,
        const std::string& message) {
        if (version != _load_version
            || !_current_track.has_value()
            || _pending_track_id != _current_track->id) {
            return;
        }

        FailPendingLoad(*_current_track, message);
    }

    void OnPlaybackStateChanged(PlaybackBackendState state) {
        if (_disposed) {
            return;
        }

        const auto is_playing = state == PlaybackBackendState::Playing;
        if (_is_playing == is_playing) {
            return;
        }

        _is_playing = is_playing;
        _backend->UpdateTransportStatus(is_playing);
        Emit(PlayingChangedEvent{is_playing});
        Emit(StateChangedEvent{});
    }

    void OnPositionChanged(PlaybackDuration position) {
        if (_disposed
            || !_current_track.has_value()
            || _source_track_id != _current_track->id) {
            return;
        }

        _position = position < zero_duration
            ? zero_duration
            : position;
        if (_duration > zero_duration && _position > _duration) {
            _position = _duration;
        }

        Emit(PositionUpdatedEvent{_position});
        Emit(StateChangedEvent{});
    }

    void OnDurationChanged(PlaybackDuration duration) {
        if (_disposed
            || !_current_track.has_value()
            || _source_track_id != _current_track->id
            || !IsValidDuration(duration)) {
            return;
        }

        _duration = duration;
        Emit(DurationUpdatedEvent{*_current_track, duration});
        Emit(StateChangedEvent{});
    }

    std::optional<std::string> GetAdjacentTrackId(int direction) {
        if (_tracks.empty()) {
            return std::nullopt;
        }

        if (_shuffle && direction > 0) {
            return GetShuffleTrackId();
        }

        return GetLinearTrackId(direction);
    }

    std::optional<std::string> GetShuffleTrackId() {
        if (_tracks.size() == 1) {
            return _repeat_mode == RepeatMode::Off
                ? std::nullopt
                : std::optional<std::string>{_tracks.front().id};
        }

        std::vector<const TrackData*> candidates;
        candidates.reserve(_tracks.size());
        for (const auto& track : _tracks) {
            if ((! _current_track.has_value() || track.id != _current_track->id)
                && !_shuffle_history.contains(track.id)) {
                candidates.push_back(&track);
            }
        }

        if (candidates.empty()) {
            if (_repeat_mode == RepeatMode::Off) {
                return std::nullopt;
            }

            _shuffle_history.clear();
            candidates.clear();
            for (const auto& track : _tracks) {
                if (!_current_track.has_value()
                    || track.id != _current_track->id) {
                    candidates.push_back(&track);
                }
            }
        }

        return candidates[_random->NextIndex(candidates.size())]->id;
    }

    std::optional<std::string> GetLinearTrackId(int direction) const {
        const auto current_index = !_current_track.has_value()
            ? 0
            : FindCurrentIndex();
        auto target_index =
            current_index + direction;
        const auto count = static_cast<int>(_tracks.size());
        if (target_index < 0 || target_index >= count) {
            if (_repeat_mode == RepeatMode::Off) {
                return std::nullopt;
            }

            target_index = (target_index + count) % count;
        }

        return _tracks[static_cast<std::size_t>(target_index)].id;
    }

    int FindCurrentIndex() const {
        if (!_current_track.has_value()) {
            return 0;
        }

        const auto found = std::find_if(
            _tracks.begin(),
            _tracks.end(),
            [this](const TrackData& track) {
                return track.id == _current_track->id;
            });
        return found == _tracks.end()
            ? 0
            : static_cast<int>(std::distance(_tracks.begin(), found));
    }

    void FailPendingLoad(
        const TrackData& track,
        const std::string& message) {
        _is_busy = false;
        _source_track_id.reset();
        _pending_track_id.reset();
        _pending_autoplay = false;
        _has_pending_seek = false;
        Emit(OpenFailedEvent{track, message});
        Emit(StateChangedEvent{});
    }

    void SetPlaybackPosition(PlaybackDuration position) {
        if (position < zero_duration) {
            position = zero_duration;
        }

        if (_backend->TrySetPosition(position)) {
            _position = position;
        }
    }

    void StopAndClearSourceCore() {
        ++_load_version;
        _pending_track_id.reset();
        _source_track_id.reset();
        _pending_autoplay = false;
        _has_pending_seek = false;
        _backend->ClearSource();
        _current_track.reset();
        _position = zero_duration;
        _duration = zero_duration;
        _is_playing = false;
        _is_busy = false;
        _backend->UpdateTransportStatus(false);
    }

    void DisposeBackend() {
        if (_disposed) {
            return;
        }

        _disposed = true;
        ++_load_version;
        _pending_track_id.reset();
        _source_track_id.reset();
        _backend->SetEventCallback({});
        _backend->Dispose();
    }

    template <typename Event>
    void Emit(Event event) {
        _pending_events.emplace_back(std::move(event));
    }

    void PublishSnapshot() {
        auto snapshot = std::make_shared<PlaybackSnapshot>();
        snapshot->tracks = _published_tracks;
        snapshot->current_track = _current_track;
        snapshot->is_playing = _is_playing;
        snapshot->is_busy = _is_busy;
        snapshot->is_muted = _is_muted;
        snapshot->shuffle = _shuffle;
        snapshot->volume = _volume;
        snapshot->repeat_mode = _repeat_mode;
        snapshot->position = _position;
        snapshot->duration = _duration;
        snapshot->progress_value =
            _duration > zero_duration
                ? std::clamp(
                    static_cast<double>(_position.count())
                        / static_cast<double>(_duration.count())
                        * 1000.0,
                    0.0,
                    1000.0)
                : 0.0;
        _snapshot.store(std::move(snapshot), std::memory_order_release);
    }

    std::shared_ptr<IPlaybackBackend> _backend;
    PlaybackOptions _options;
    std::shared_ptr<IPlaybackExecutor> _executor;
    std::shared_ptr<IRandomSource> _random;

    std::mutex _mailbox_mutex;
    std::deque<WorkItem> _work;
    bool _drain_scheduled = false;
    bool _shutting_down = false;
    bool _disposed = false;

    std::vector<TrackData> _tracks;
    std::shared_ptr<const std::vector<TrackData>> _published_tracks;
    std::optional<TrackData> _current_track;
    std::optional<std::string> _pending_track_id;
    std::optional<std::string> _source_track_id;
    std::unordered_set<std::string> _shuffle_history;

    std::uint64_t _load_version = 0;
    double _volume = 0.8;
    bool _is_muted = false;
    bool _shuffle = false;
    RepeatMode _repeat_mode = RepeatMode::All;
    bool _has_pending_seek = false;
    PlaybackDuration _pending_seek{};
    bool _pending_autoplay = false;
    bool _is_playing = false;
    bool _is_busy = false;
    bool _handling_media_ended = false;
    PlaybackDuration _position{};
    PlaybackDuration _duration{};
    std::vector<PlaybackEvent> _pending_events;
    std::atomic<std::shared_ptr<const PlaybackSnapshot>> _snapshot;
};

PlaybackEngine::PlaybackEngine(
    std::shared_ptr<IPlaybackBackend> backend,
    PlaybackOptions options,
    std::shared_ptr<IPlaybackExecutor> executor)
    : _impl(std::make_unique<Impl>(
          std::move(backend),
          std::move(options),
          std::move(executor))) {}

PlaybackEngine::~PlaybackEngine() = default;

std::future<void> PlaybackEngine::SetQueue(
    std::vector<TrackData> tracks) {
    return _impl->SetQueue(std::move(tracks));
}

std::future<void> PlaybackEngine::ClearQueue() {
    return _impl->ClearQueue();
}

std::future<PlaybackSelectionResult> PlaybackEngine::SelectTrack(
    TrackData track,
    bool autoplay,
    PlaybackDuration start_at) {
    return _impl->SelectTrack(
        std::move(track),
        autoplay,
        start_at);
}

std::future<void> PlaybackEngine::TogglePlayPause() {
    return _impl->TogglePlayPause();
}

std::future<void> PlaybackEngine::PlayAll() {
    return _impl->PlayAll();
}

std::future<bool> PlaybackEngine::Next() {
    return _impl->Next();
}

std::future<void> PlaybackEngine::Previous() {
    return _impl->Previous();
}

std::future<bool> PlaybackEngine::SeekToFraction(double fraction) {
    return _impl->SeekToFraction(fraction);
}

std::future<bool> PlaybackEngine::SeekBy(PlaybackDuration delta) {
    return _impl->SeekBy(delta);
}

std::future<void> PlaybackEngine::SetVolume(double volume) {
    return _impl->SetVolume(volume);
}

std::future<void> PlaybackEngine::ToggleMute() {
    return _impl->ToggleMute();
}

std::future<void> PlaybackEngine::ToggleShuffle() {
    return _impl->ToggleShuffle();
}

std::future<void> PlaybackEngine::CycleRepeatMode() {
    return _impl->CycleRepeatMode();
}

std::future<void> PlaybackEngine::Flush() {
    return _impl->Flush();
}

void PlaybackEngine::PostBackendEvent(BackendEvent event) {
    _impl->PostBackendEvent(std::move(event));
}

std::shared_ptr<const PlaybackSnapshot> PlaybackEngine::Snapshot()
    const noexcept {
    return _impl->Snapshot();
}

} // namespace micatune::playback
