// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "pch.h"
#include "ProbeMediaPlayerBackend.h"

#include <exception>

namespace MicaTune::MediaPlayer::Probe {

namespace {

namespace WF = winrt::Windows::Foundation;
namespace WMC = winrt::Windows::Media::Core;
namespace WM = winrt::Windows::Media;
namespace WMP = winrt::Windows::Media::Playback;
namespace WS = winrt::Windows::Storage;

using micatune::playback::BackendEvent;
using micatune::playback::IPlaybackBackend;
using micatune::playback::PlaybackBackendState;
using micatune::playback::PlaybackDuration;
using micatune::playback::zero_duration;
using FileOperation = WF::IAsyncOperation<WS::StorageFile>;

PlaybackDuration ToPlaybackDuration(WF::TimeSpan value) {
    return std::chrono::duration_cast<PlaybackDuration>(value);
}

WF::TimeSpan ToTimeSpan(PlaybackDuration value) {
    return std::chrono::duration_cast<WF::TimeSpan>(value);
}

PlaybackBackendState MapPlaybackState(
    WMP::MediaPlaybackState state) noexcept {
    switch (state) {
    case WMP::MediaPlaybackState::Playing:
        return PlaybackBackendState::Playing;
    case WMP::MediaPlaybackState::Paused:
        return PlaybackBackendState::Paused;
    default:
        return PlaybackBackendState::None;
    }
}

std::string ErrorMessage(
    const WMP::MediaPlayerFailedEventArgs& args) {
    try {
        const auto message = args.ErrorMessage();
        if (!message.empty()) {
            return winrt::to_string(message);
        }
    } catch (...) {
    }

    try {
        return "MediaPlayer error " + std::to_string(
            static_cast<int>(args.Error()));
    } catch (...) {
        return "MediaPlayer failed.";
    }
}

bool IsCancellation(const winrt::hresult_error& error) noexcept {
    return error.code() == HRESULT_FROM_WIN32(ERROR_CANCELLED)
        || error.code() == E_ABORT;
}

struct EventTokens {
    winrt::event_token media_opened{};
    winrt::event_token media_ended{};
    winrt::event_token media_failed{};
    winrt::event_token playback_state_changed{};
    winrt::event_token position_changed{};
    winrt::event_token natural_duration_changed{};
    winrt::event_token next_received{};
    winrt::event_token previous_received{};
};

} // namespace

struct ProbeMediaPlayerBackend::Impl {
    std::mutex source_mutex;
    mutable std::mutex state_mutex;
    std::condition_variable state_changed;
    std::atomic<bool> disposed{false};

    WMP::MediaPlayer player{nullptr};
    WMP::MediaPlaybackSession session{nullptr};
    WMP::MediaPlaybackCommandManager command_manager{nullptr};
    WM::SystemMediaTransportControls controls{nullptr};
    EventTokens tokens{};

    IPlaybackBackend::EventCallback callback;
    FileOperation pending_file_operation{nullptr};
    std::deque<std::chrono::milliseconds> queued_load_delays;
    std::vector<std::uint64_t> applied_versions;

    std::uint64_t latest_version = 0;
    std::uint64_t pending_version = 0;
    std::uint64_t active_version = 0;
    bool source_pending = false;
    bool source_open = false;
    bool command_manager_enabled = false;
    bool next_behavior_always = false;
    bool previous_behavior_always = false;
    bool controls_enabled = false;
    bool controls_next_enabled = false;
    bool controls_previous_enabled = false;
    bool command_subscriptions_active = false;
    Telemetry telemetry;

    void IncrementOperationErrors() noexcept {
        std::lock_guard lock(state_mutex);
        ++telemetry.operation_error_count;
    }
};

namespace {

using BackendImpl = ProbeMediaPlayerBackend::Impl;

class InFlightGuard {
public:
    explicit InFlightGuard(std::shared_ptr<BackendImpl> impl)
        : _impl(std::move(impl)) {}

    ~InFlightGuard() {
        if (!_impl) {
            return;
        }

        {
            std::lock_guard lock(_impl->state_mutex);
            if (_impl->telemetry.in_flight_loads > 0) {
                --_impl->telemetry.in_flight_loads;
            }
        }
        _impl->state_changed.notify_all();
    }

    InFlightGuard(const InFlightGuard&) = delete;
    InFlightGuard& operator=(const InFlightGuard&) = delete;

private:
    std::shared_ptr<BackendImpl> _impl;
};

void InvokeCallback(
    const IPlaybackBackend::EventCallback& callback,
    BackendEvent event) {
    if (!callback) {
        return;
    }

    try {
        callback(std::move(event));
    } catch (...) {
    }
}

void HandleMediaOpened(
    const std::shared_ptr<BackendImpl>& impl) {
    IPlaybackBackend::EventCallback callback;
    std::uint64_t version = 0;

    {
        std::lock_guard lock(impl->state_mutex);
        if (impl->disposed.load(std::memory_order_acquire)) {
            ++impl->telemetry.events_after_dispose;
            return;
        }

        if (!impl->source_pending || impl->pending_version == 0) {
            ++impl->telemetry.suppressed_event_count;
            return;
        }

        version = impl->pending_version;
        impl->pending_version = 0;
        impl->source_pending = false;
        impl->source_open = true;
        impl->active_version = version;
        callback = impl->callback;
        ++impl->telemetry.media_opened_forwarded;
    }

    PlaybackDuration duration = zero_duration;
    try {
        duration = ToPlaybackDuration(impl->session.NaturalDuration());
    } catch (...) {
        impl->IncrementOperationErrors();
    }

    InvokeCallback(
        callback,
        micatune::playback::MediaOpenedEvent{
            version,
            duration});
}

void HandleMediaEnded(
    const std::shared_ptr<BackendImpl>& impl) {
    IPlaybackBackend::EventCallback callback;

    {
        std::lock_guard lock(impl->state_mutex);
        if (impl->disposed.load(std::memory_order_acquire)) {
            ++impl->telemetry.events_after_dispose;
            return;
        }

        if (!impl->source_open || impl->active_version == 0) {
            ++impl->telemetry.suppressed_event_count;
            return;
        }

        callback = impl->callback;
        ++impl->telemetry.media_ended_forwarded;
    }

    InvokeCallback(
        callback,
        micatune::playback::MediaEndedEvent{});
}

void HandleMediaFailed(
    const std::shared_ptr<BackendImpl>& impl,
    std::string message) {
    IPlaybackBackend::EventCallback callback;

    {
        std::lock_guard lock(impl->state_mutex);
        if (impl->disposed.load(std::memory_order_acquire)) {
            ++impl->telemetry.events_after_dispose;
            return;
        }

        if (!impl->source_pending && !impl->source_open) {
            ++impl->telemetry.suppressed_event_count;
            return;
        }

        callback = impl->callback;
        ++impl->telemetry.media_failed_forwarded;
    }

    InvokeCallback(
        callback,
        micatune::playback::MediaFailedEvent{std::move(message)});
}

void HandlePlaybackStateChanged(
    const std::shared_ptr<BackendImpl>& impl) {
    PlaybackBackendState mapped = PlaybackBackendState::None;
    try {
        mapped = MapPlaybackState(impl->session.PlaybackState());
    } catch (...) {
        impl->IncrementOperationErrors();
    }

    IPlaybackBackend::EventCallback callback;
    {
        std::lock_guard lock(impl->state_mutex);
        if (impl->disposed.load(std::memory_order_acquire)) {
            ++impl->telemetry.events_after_dispose;
            return;
        }

        if (!impl->source_open || impl->active_version == 0) {
            ++impl->telemetry.suppressed_event_count;
            return;
        }

        callback = impl->callback;
    }

    InvokeCallback(
        callback,
        micatune::playback::PlaybackStateChangedEvent{mapped});
}

void HandlePositionChanged(
    const std::shared_ptr<BackendImpl>& impl) {
    PlaybackDuration position = zero_duration;
    try {
        position = ToPlaybackDuration(impl->session.Position());
    } catch (...) {
        impl->IncrementOperationErrors();
        return;
    }

    IPlaybackBackend::EventCallback callback;
    {
        std::lock_guard lock(impl->state_mutex);
        if (impl->disposed.load(std::memory_order_acquire)) {
            ++impl->telemetry.events_after_dispose;
            return;
        }

        if (!impl->source_open || impl->active_version == 0) {
            ++impl->telemetry.suppressed_event_count;
            return;
        }

        callback = impl->callback;
    }

    InvokeCallback(
        callback,
        micatune::playback::PositionChangedEvent{position});
}

void HandleNaturalDurationChanged(
    const std::shared_ptr<BackendImpl>& impl) {
    PlaybackDuration duration = zero_duration;
    try {
        duration = ToPlaybackDuration(impl->session.NaturalDuration());
    } catch (...) {
        impl->IncrementOperationErrors();
        return;
    }

    IPlaybackBackend::EventCallback callback;
    {
        std::lock_guard lock(impl->state_mutex);
        if (impl->disposed.load(std::memory_order_acquire)) {
            ++impl->telemetry.events_after_dispose;
            return;
        }

        if ((!impl->source_pending && !impl->source_open)
            || (impl->source_open && impl->active_version == 0)) {
            ++impl->telemetry.suppressed_event_count;
            return;
        }

        callback = impl->callback;
    }

    InvokeCallback(
        callback,
        micatune::playback::DurationChangedEvent{duration});
}

void HandleNextRequested(
    const std::shared_ptr<BackendImpl>& impl,
    const WMP::MediaPlaybackCommandManagerNextReceivedEventArgs& args) {
    bool handled = false;
    try {
        args.Handled(true);
        handled = args.Handled();
    } catch (...) {
        impl->IncrementOperationErrors();
    }

    IPlaybackBackend::EventCallback callback;
    {
        std::lock_guard lock(impl->state_mutex);
        ++impl->telemetry.next_command_count;
        if (handled) {
            ++impl->telemetry.next_handled_count;
        }

        if (impl->disposed.load(std::memory_order_acquire)) {
            ++impl->telemetry.events_after_dispose;
            return;
        }

        callback = impl->callback;
    }

    InvokeCallback(
        callback,
        micatune::playback::NextRequestedEvent{});
}

void HandlePreviousRequested(
    const std::shared_ptr<BackendImpl>& impl,
    const WMP::MediaPlaybackCommandManagerPreviousReceivedEventArgs& args) {
    bool handled = false;
    try {
        args.Handled(true);
        handled = args.Handled();
    } catch (...) {
        impl->IncrementOperationErrors();
    }

    IPlaybackBackend::EventCallback callback;
    {
        std::lock_guard lock(impl->state_mutex);
        ++impl->telemetry.previous_command_count;
        if (handled) {
            ++impl->telemetry.previous_handled_count;
        }

        if (impl->disposed.load(std::memory_order_acquire)) {
            ++impl->telemetry.events_after_dispose;
            return;
        }

        callback = impl->callback;
    }

    InvokeCallback(
        callback,
        micatune::playback::PreviousRequestedEvent{});
}

void SimulateCommand(
    const std::shared_ptr<BackendImpl>& impl,
    bool is_next) {
    IPlaybackBackend::EventCallback callback;
    {
        std::lock_guard lock(impl->state_mutex);
        if (is_next) {
            ++impl->telemetry.simulated_next_command_count;
        } else {
            ++impl->telemetry.simulated_previous_command_count;
        }

        if (impl->disposed.load(std::memory_order_acquire)) {
            ++impl->telemetry.events_after_dispose;
            return;
        }

        callback = impl->callback;
    }

    if (is_next) {
        InvokeCallback(
            callback,
            micatune::playback::NextRequestedEvent{});
    } else {
        InvokeCallback(
            callback,
            micatune::playback::PreviousRequestedEvent{});
    }
}

void RefreshSmtcConfiguration(const std::shared_ptr<BackendImpl>& impl) {
    try {
        const auto command_manager_enabled =
            impl->command_manager.IsEnabled();
        const auto next_behavior_always =
            impl->command_manager.NextBehavior().EnablingRule()
            == WMP::MediaCommandEnablingRule::Always;
        const auto previous_behavior_always =
            impl->command_manager.PreviousBehavior().EnablingRule()
            == WMP::MediaCommandEnablingRule::Always;
        const auto controls_enabled = impl->controls.IsEnabled();
        const auto controls_next_enabled =
            impl->controls.IsNextEnabled();
        const auto controls_previous_enabled =
            impl->controls.IsPreviousEnabled();

        std::lock_guard lock(impl->state_mutex);
        impl->command_manager_enabled = command_manager_enabled;
        impl->next_behavior_always = next_behavior_always;
        impl->previous_behavior_always = previous_behavior_always;
        impl->controls_enabled = controls_enabled;
        impl->controls_next_enabled = controls_next_enabled;
        impl->controls_previous_enabled = controls_previous_enabled;
    } catch (...) {
        impl->IncrementOperationErrors();
    }
}

winrt::fire_and_forget ResolveSourceAsync(
    std::shared_ptr<BackendImpl> impl,
    std::uint64_t version,
    std::chrono::milliseconds delay,
    FileOperation operation) {
    InFlightGuard in_flight(impl);

    try {
        WS::StorageFile file{nullptr};
        try {
            file = co_await operation;
        } catch (const winrt::hresult_error& error) {
            IPlaybackBackend::EventCallback callback;
            std::string message;
            bool current = false;
            bool disposed = false;
            bool canceled = IsCancellation(error);

            {
                std::lock_guard lock(impl->state_mutex);
                disposed = impl->disposed.load(std::memory_order_acquire);
                if (canceled) {
                    ++impl->telemetry.cancel_observed_count;
                }

                if (disposed) {
                    ++impl->telemetry.async_completions_after_dispose;
                } else if (impl->latest_version != version) {
                    ++impl->telemetry.stale_completion_count;
                } else {
                    current = true;
                    impl->pending_version = 0;
                    impl->source_pending = false;
                    impl->source_open = false;
                    impl->pending_file_operation = nullptr;
                    callback = impl->callback;
                    try {
                        message = winrt::to_string(error.message());
                    } catch (...) {
                        message = "Unable to resolve media source.";
                    }
                }
            }

            if (current) {
                InvokeCallback(
                    callback,
                    micatune::playback::SourceLoadFailedEvent{
                        version,
                        std::move(message)});
            }
            co_return;
        }

        if (delay.count() > 0) {
            co_await winrt::resume_after(delay);
        }

        std::unique_lock source_lock(impl->source_mutex);
        bool current = false;
        bool disposed = false;

        {
            std::lock_guard lock(impl->state_mutex);
            disposed = impl->disposed.load(std::memory_order_acquire);
            if (!disposed && impl->latest_version == version) {
                impl->pending_version = version;
                impl->source_pending = true;
                impl->source_open = false;
                impl->active_version = 0;
                impl->pending_file_operation = nullptr;
                current = true;
            }
        }

        if (disposed) {
            {
                std::lock_guard lock(impl->state_mutex);
                ++impl->telemetry.async_completions_after_dispose;
            }
            co_return;
        }

        if (!current) {
            {
                std::lock_guard lock(impl->state_mutex);
                ++impl->telemetry.stale_completion_count;
            }
            co_return;
        }

        try {
            const auto source = WMC::MediaSource::CreateFromStorageFile(file);
            impl->player.Source(source);

            {
                std::lock_guard lock(impl->state_mutex);
                ++impl->telemetry.load_accepted;
                ++impl->telemetry.source_apply_count;
                impl->telemetry.last_applied_version = version;
                impl->applied_versions.push_back(version);
            }
        } catch (const winrt::hresult_error& error) {
            IPlaybackBackend::EventCallback callback;
            std::string message;
            {
                std::lock_guard lock(impl->state_mutex);
                impl->pending_version = 0;
                impl->source_pending = false;
                impl->source_open = false;
                callback = impl->callback;
                try {
                    message = winrt::to_string(error.message());
                } catch (...) {
                    message = "Unable to apply media source.";
                }
            }

            InvokeCallback(
                callback,
                micatune::playback::SourceLoadFailedEvent{
                    version,
                    std::move(message)});
        }
    } catch (...) {
        impl->IncrementOperationErrors();
    }
}

} // namespace

ProbeMediaPlayerBackend::ProbeMediaPlayerBackend()
    : _impl(std::make_shared<Impl>()) {
    auto impl = _impl;
    impl->player = WMP::MediaPlayer{};
    impl->player.AutoPlay(false);
    impl->player.Volume(0.0);
    impl->player.IsMuted(true);
    impl->session = impl->player.PlaybackSession();
    impl->command_manager = impl->player.CommandManager();
    impl->controls = impl->player.SystemMediaTransportControls();
    impl->controls.IsEnabled(true);
    impl->controls.IsPlayEnabled(true);
    impl->controls.IsPauseEnabled(true);
    impl->controls.IsNextEnabled(true);
    impl->controls.IsPreviousEnabled(true);

    impl->command_manager.IsEnabled(true);
    impl->command_manager.NextBehavior().EnablingRule(
        WMP::MediaCommandEnablingRule::Always);
    impl->command_manager.PreviousBehavior().EnablingRule(
        WMP::MediaCommandEnablingRule::Always);
    RefreshSmtcConfiguration(impl);

    std::weak_ptr<Impl> weak = impl;
    impl->tokens.media_opened = impl->player.MediaOpened(
        [weak](
            const WMP::MediaPlayer&,
            const WF::IInspectable&) {
            if (auto state = weak.lock()) {
                HandleMediaOpened(state);
            }
        });
    impl->tokens.media_ended = impl->player.MediaEnded(
        [weak](
            const WMP::MediaPlayer&,
            const WF::IInspectable&) {
            if (auto state = weak.lock()) {
                HandleMediaEnded(state);
            }
        });
    impl->tokens.media_failed = impl->player.MediaFailed(
        [weak](
            const WMP::MediaPlayer&,
            const WMP::MediaPlayerFailedEventArgs& args) {
            if (auto state = weak.lock()) {
                HandleMediaFailed(state, ErrorMessage(args));
            }
        });
    impl->tokens.playback_state_changed =
        impl->session.PlaybackStateChanged(
            [weak](
                const WMP::MediaPlaybackSession&,
                const WF::IInspectable&) {
                if (auto state = weak.lock()) {
                    HandlePlaybackStateChanged(state);
                }
            });
    impl->tokens.position_changed = impl->session.PositionChanged(
        [weak](
            const WMP::MediaPlaybackSession&,
            const WF::IInspectable&) {
            if (auto state = weak.lock()) {
                HandlePositionChanged(state);
            }
        });
    impl->tokens.natural_duration_changed =
        impl->session.NaturalDurationChanged(
            [weak](
                const WMP::MediaPlaybackSession&,
                const WF::IInspectable&) {
                if (auto state = weak.lock()) {
                    HandleNaturalDurationChanged(state);
                }
            });
    impl->tokens.next_received = impl->command_manager.NextReceived(
        [weak](
            const WMP::MediaPlaybackCommandManager&,
            const WMP::MediaPlaybackCommandManagerNextReceivedEventArgs& args) {
            if (auto state = weak.lock()) {
                HandleNextRequested(state, args);
            }
        });
    impl->tokens.previous_received = impl->command_manager.PreviousReceived(
        [weak](
            const WMP::MediaPlaybackCommandManager&,
            const WMP::MediaPlaybackCommandManagerPreviousReceivedEventArgs& args) {
            if (auto state = weak.lock()) {
                HandlePreviousRequested(state, args);
            }
        });
    {
        std::lock_guard lock(impl->state_mutex);
        impl->command_subscriptions_active = true;
    }
}

ProbeMediaPlayerBackend::~ProbeMediaPlayerBackend() {
    Dispose();
}

void ProbeMediaPlayerBackend::SetEventCallback(EventCallback callback) {
    const auto impl = _impl;
    std::lock_guard lock(impl->state_mutex);
    if (!impl->disposed.load(std::memory_order_acquire)) {
        impl->callback = std::move(callback);
    }
}

ProbeMediaPlayerBackend::SourceLoadResult
ProbeMediaPlayerBackend::LoadSource(
    const TrackData& track,
    std::uint64_t source_version) {
    const auto impl = _impl;

    std::unique_lock source_lock(impl->source_mutex);
    std::chrono::milliseconds delay{0};
    FileOperation previous{nullptr};

    {
        std::lock_guard lock(impl->state_mutex);
        ++impl->telemetry.load_requests;
        if (impl->disposed.load(std::memory_order_acquire)) {
            ++impl->telemetry.operation_error_count;
            return SourceLoadResult::Failed("Playback backend is disposed.");
        }

        impl->latest_version = source_version;
        impl->telemetry.latest_version = source_version;
        impl->pending_version = 0;
        impl->active_version = 0;
        impl->source_pending = false;
        impl->source_open = false;
        previous = std::move(impl->pending_file_operation);
        impl->pending_file_operation = nullptr;

        if (!impl->queued_load_delays.empty()) {
            delay = impl->queued_load_delays.front();
            impl->queued_load_delays.pop_front();
        }
    }

    if (previous) {
        {
            std::lock_guard lock(impl->state_mutex);
            ++impl->telemetry.cancel_request_count;
        }

        try {
            previous.Cancel();
        } catch (...) {
            impl->IncrementOperationErrors();
        }
    }

    try {
        impl->player.Pause();
        impl->player.Source(nullptr);
    } catch (...) {
        impl->IncrementOperationErrors();
    }

    FileOperation operation{nullptr};
    try {
        operation = WS::StorageFile::GetFileFromPathAsync(
            winrt::hstring{track.file_path.native()});
    } catch (const winrt::hresult_error& error) {
        std::string message;
        try {
            message = winrt::to_string(error.message());
        } catch (...) {
            message = "Unable to resolve media source.";
        }

        {
            std::lock_guard lock(impl->state_mutex);
            ++impl->telemetry.load_immediate_failures;
        }
        return SourceLoadResult::Failed(std::move(message));
    }

    {
        std::lock_guard lock(impl->state_mutex);
        if (impl->disposed.load(std::memory_order_acquire)
            || impl->latest_version != source_version) {
            ++impl->telemetry.stale_completion_count;
            source_lock.unlock();
            try {
                operation.Cancel();
            } catch (...) {
                impl->IncrementOperationErrors();
            }
            return SourceLoadResult::Accepted();
        }

        impl->pending_file_operation = operation;
        ++impl->telemetry.in_flight_loads;
    }

    source_lock.unlock();
    ResolveSourceAsync(
        impl,
        source_version,
        delay,
        operation);
    return SourceLoadResult::Accepted();
}

bool ProbeMediaPlayerBackend::TrySetPosition(PlaybackDuration position) {
    const auto impl = _impl;
    if (!impl || impl->disposed.load(std::memory_order_acquire)) {
        return false;
    }

    try {
        impl->session.Position(ToTimeSpan(position));
        return true;
    } catch (...) {
        impl->IncrementOperationErrors();
        return false;
    }
}

void ProbeMediaPlayerBackend::ClearSource() {
    const auto impl = _impl;
    if (!impl) {
        return;
    }

    std::unique_lock source_lock(impl->source_mutex);
    FileOperation pending{nullptr};

    {
        std::lock_guard lock(impl->state_mutex);
        if (impl->disposed.load(std::memory_order_acquire)) {
            return;
        }

        ++impl->latest_version;
        impl->pending_version = 0;
        impl->active_version = 0;
        impl->source_pending = false;
        impl->source_open = false;
        pending = std::move(impl->pending_file_operation);
        impl->pending_file_operation = nullptr;
    }

    if (pending) {
        {
            std::lock_guard lock(impl->state_mutex);
            ++impl->telemetry.cancel_request_count;
        }

        try {
            pending.Cancel();
        } catch (...) {
            impl->IncrementOperationErrors();
        }
    }

    try {
        impl->player.Pause();
        impl->player.Source(nullptr);
    } catch (...) {
        impl->IncrementOperationErrors();
    }
}

void ProbeMediaPlayerBackend::Play() {
    const auto impl = _impl;
    if (!impl || impl->disposed.load(std::memory_order_acquire)) {
        return;
    }

    try {
        impl->player.Play();
    } catch (...) {
        impl->IncrementOperationErrors();
    }
}

void ProbeMediaPlayerBackend::Pause() {
    const auto impl = _impl;
    if (!impl || impl->disposed.load(std::memory_order_acquire)) {
        return;
    }

    try {
        impl->player.Pause();
    } catch (...) {
        impl->IncrementOperationErrors();
    }
}

void ProbeMediaPlayerBackend::SetVolume(double volume) {
    const auto impl = _impl;
    if (!impl || impl->disposed.load(std::memory_order_acquire)) {
        return;
    }

    if (!std::isfinite(volume)) {
        volume = 0.0;
    }
    volume = std::clamp(volume, 0.0, 1.0);

    try {
        impl->player.Volume(volume);
    } catch (...) {
        impl->IncrementOperationErrors();
    }
}

void ProbeMediaPlayerBackend::SetMuted(bool is_muted) {
    const auto impl = _impl;
    if (!impl || impl->disposed.load(std::memory_order_acquire)) {
        return;
    }

    try {
        impl->player.IsMuted(is_muted);
    } catch (...) {
        impl->IncrementOperationErrors();
    }
}

void ProbeMediaPlayerBackend::UpdateMetadata(const TrackData& track) {
    const auto impl = _impl;
    if (!impl || impl->disposed.load(std::memory_order_acquire)) {
        return;
    }

    try {
        impl->controls.IsEnabled(true);
        impl->controls.IsPlayEnabled(true);
        impl->controls.IsPauseEnabled(true);
        impl->controls.IsNextEnabled(true);
        impl->controls.IsPreviousEnabled(true);
        impl->command_manager.IsEnabled(true);
        RefreshSmtcConfiguration(impl);

        auto updater = impl->controls.DisplayUpdater();
        updater.Type(WM::MediaPlaybackType::Music);

        auto music = updater.MusicProperties();
        music.Title(winrt::to_hstring(track.title));
        music.Artist(L"MicaTune MediaPlayer Probe");
        music.AlbumTitle(winrt::to_hstring(track.extension));
        updater.Update();

        std::lock_guard lock(impl->state_mutex);
        ++impl->telemetry.metadata_update_count;
    } catch (...) {
        impl->IncrementOperationErrors();
    }
}

void ProbeMediaPlayerBackend::UpdateTransportStatus(bool is_playing) {
    const auto impl = _impl;
    if (!impl || impl->disposed.load(std::memory_order_acquire)) {
        return;
    }

    try {
        impl->controls.PlaybackStatus(
            is_playing
                ? WM::MediaPlaybackStatus::Playing
                : WM::MediaPlaybackStatus::Paused);

        std::lock_guard lock(impl->state_mutex);
        ++impl->telemetry.transport_update_count;
    } catch (...) {
        impl->IncrementOperationErrors();
    }
}

PlaybackBackendState ProbeMediaPlayerBackend::State() const noexcept {
    try {
        if (!_impl
            || _impl->disposed.load(std::memory_order_acquire)) {
            return PlaybackBackendState::None;
        }

        return MapPlaybackState(_impl->session.PlaybackState());
    } catch (...) {
        return PlaybackBackendState::None;
    }
}

void ProbeMediaPlayerBackend::Dispose() {
    const auto impl = _impl;
    if (!impl) {
        return;
    }

    std::unique_lock source_lock(impl->source_mutex);
    FileOperation pending{nullptr};

    {
        std::lock_guard lock(impl->state_mutex);
        if (impl->disposed.load(std::memory_order_acquire)) {
            return;
        }

        impl->disposed.store(true, std::memory_order_release);
        ++impl->latest_version;
        impl->pending_version = 0;
        impl->active_version = 0;
        impl->source_pending = false;
        impl->source_open = false;
        impl->callback = {};
        pending = std::move(impl->pending_file_operation);
        impl->pending_file_operation = nullptr;
    }

    if (pending) {
        {
            std::lock_guard lock(impl->state_mutex);
            ++impl->telemetry.cancel_request_count;
        }

        try {
            pending.Cancel();
        } catch (...) {
            impl->IncrementOperationErrors();
        }
    }

    const auto remove_handler = [impl](auto&& remove) {
        try {
            remove();
        } catch (...) {
            impl->IncrementOperationErrors();
        }
    };
    remove_handler([&] {
        impl->player.MediaOpened(impl->tokens.media_opened);
    });
    remove_handler([&] {
        impl->player.MediaEnded(impl->tokens.media_ended);
    });
    remove_handler([&] {
        impl->player.MediaFailed(impl->tokens.media_failed);
    });
    remove_handler([&] {
        impl->session.PlaybackStateChanged(
            impl->tokens.playback_state_changed);
    });
    remove_handler([&] {
        impl->session.PositionChanged(
            impl->tokens.position_changed);
    });
    remove_handler([&] {
        impl->session.NaturalDurationChanged(
            impl->tokens.natural_duration_changed);
    });
    remove_handler([&] {
        impl->command_manager.NextReceived(
            impl->tokens.next_received);
    });
    remove_handler([&] {
        impl->command_manager.PreviousReceived(
            impl->tokens.previous_received);
    });
    {
        std::lock_guard lock(impl->state_mutex);
        impl->command_subscriptions_active = false;
    }

    try {
        impl->player.Pause();
        impl->player.Source(nullptr);
        impl->player.Close();
    } catch (...) {
        impl->IncrementOperationErrors();
    }
}

void ProbeMediaPlayerBackend::QueueLoadDelay(
    std::chrono::milliseconds delay) {
    const auto impl = _impl;
    if (!impl) {
        return;
    }

    std::lock_guard lock(impl->state_mutex);
    impl->queued_load_delays.push_back(delay);
}

void ProbeMediaPlayerBackend::SimulateNextCommandForProbe() {
    if (_impl) {
        SimulateCommand(_impl, true);
    }
}

void ProbeMediaPlayerBackend::SimulatePreviousCommandForProbe() {
    if (_impl) {
        SimulateCommand(_impl, false);
    }
}

ProbeMediaPlayerBackend::Telemetry
ProbeMediaPlayerBackend::GetTelemetry() const {
    const auto impl = _impl;
    if (!impl) {
        return {};
    }

    std::lock_guard lock(impl->state_mutex);
    Telemetry result = impl->telemetry;
    result.latest_version = impl->latest_version;
    result.pending_version = impl->pending_version;
    result.active_version = impl->active_version;
    result.source_pending = impl->source_pending;
    result.source_open = impl->source_open;
    result.disposed = impl->disposed.load(std::memory_order_acquire);
    result.command_manager_enabled =
        impl->command_manager_enabled;
    result.next_behavior_always = impl->next_behavior_always;
    result.previous_behavior_always =
        impl->previous_behavior_always;
    result.controls_enabled = impl->controls_enabled;
    result.controls_next_enabled =
        impl->controls_next_enabled;
    result.controls_previous_enabled =
        impl->controls_previous_enabled;
    result.command_subscriptions_active =
        impl->command_subscriptions_active;
    return result;
}

std::vector<std::uint64_t>
ProbeMediaPlayerBackend::AppliedVersions() const {
    const auto impl = _impl;
    if (!impl) {
        return {};
    }

    std::lock_guard lock(impl->state_mutex);
    return impl->applied_versions;
}

} // namespace MicaTune::MediaPlayer::Probe
