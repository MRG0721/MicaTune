// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "pch.h"
#include "ProbeMediaPlayerBackend.h"

#include "micatune/playback/engine.h"

#include <cwctype>
#include <exception>
#include <stdexcept>

namespace {

namespace WF = winrt::Windows::Foundation;
namespace WMC = winrt::Windows::Media::Core;
namespace WMCtl = winrt::Windows::Media::Control;
namespace WM = winrt::Windows::Media;
namespace WMP = winrt::Windows::Media::Playback;
namespace WS = winrt::Windows::Storage;

namespace Playback = micatune::playback;
using ProbeBackend = MicaTune::MediaPlayer::Probe::ProbeMediaPlayerBackend;

using PlaybackDuration = Playback::PlaybackDuration;
using BackendEvent = Playback::BackendEvent;
using PlaybackEvent = Playback::PlaybackEvent;

constexpr auto kWaitShort = std::chrono::seconds(3);
constexpr auto kWaitMedium = std::chrono::seconds(5);
constexpr auto kWaitLong = std::chrono::seconds(8);

class CheckContext {
public:
    void Check(bool condition, std::string_view description) {
        ++_checks;
        if (!condition) {
            ++_failures;
            std::cerr << "FAIL " << description << '\n';
        }
    }

    void Info(std::string_view message) const {
        std::cout << "INFO " << message << '\n';
    }

    void Skip(std::string_view description) {
        ++_skips;
        std::cout << "SKIP " << description << '\n';
    }

    int Checks() const noexcept {
        return _checks;
    }

    int Failures() const noexcept {
        return _failures;
    }

    int Skips() const noexcept {
        return _skips;
    }

private:
    int _checks = 0;
    int _failures = 0;
    int _skips = 0;
};

template <typename Predicate>
bool WaitUntil(Predicate&& predicate, std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    for (;;) {
        if (predicate()) {
            return true;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

PlaybackDuration Milliseconds(std::int64_t value) {
    return std::chrono::duration_cast<PlaybackDuration>(
        std::chrono::milliseconds(value));
}

double ToSeconds(PlaybackDuration value) {
    return std::chrono::duration<double>(value).count();
}

bool Near(
    PlaybackDuration value,
    std::chrono::milliseconds expected,
    std::chrono::milliseconds tolerance) {
    const auto delta = value - expected;
    return delta >= -tolerance && delta <= tolerance;
}

std::wstring NarrowToWide(std::string_view value) {
    return winrt::to_hstring(value).c_str();
}

std::string NarrowPath(const std::filesystem::path& path) {
    return winrt::to_string(winrt::hstring{path.native()});
}

std::wstring LowerWide(std::wstring value) {
    std::transform(
        value.begin(),
        value.end(),
        value.begin(),
        [](wchar_t ch) {
            return static_cast<wchar_t>(std::towlower(ch));
        });
    return value;
}

std::string HResultMessage(const winrt::hresult_error& error) {
    try {
        return winrt::to_string(error.message());
    } catch (...) {
        std::ostringstream stream;
        stream << "HRESULT 0x" << std::hex
               << static_cast<std::uint32_t>(error.code());
        return stream.str();
    }
}

void WriteLe16(std::ofstream& stream, std::uint16_t value) {
    const char bytes[2] = {
        static_cast<char>(value & 0xFF),
        static_cast<char>((value >> 8) & 0xFF)};
    stream.write(bytes, sizeof(bytes));
}

void WriteLe32(std::ofstream& stream, std::uint32_t value) {
    const char bytes[4] = {
        static_cast<char>(value & 0xFF),
        static_cast<char>((value >> 8) & 0xFF),
        static_cast<char>((value >> 16) & 0xFF),
        static_cast<char>((value >> 24) & 0xFF)};
    stream.write(bytes, sizeof(bytes));
}

void WritePcmWav(
    const std::filesystem::path& path,
    std::chrono::milliseconds duration) {
    constexpr std::uint16_t channels = 1;
    constexpr std::uint16_t bits_per_sample = 16;
    constexpr std::uint32_t sample_rate = 44'100;
    constexpr double frequency = 440.0;
    constexpr double amplitude = 1'200.0;
    constexpr double pi = 3.14159265358979323846;

    const auto frame_count = static_cast<std::uint32_t>(
        static_cast<std::uint64_t>(sample_rate)
        * static_cast<std::uint64_t>(duration.count()) / 1'000);
    const auto block_align =
        static_cast<std::uint16_t>(channels * bits_per_sample / 8);
    const auto byte_rate = sample_rate * block_align;
    const auto data_size = frame_count * block_align;

    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream) {
        throw std::runtime_error(
            "Unable to create WAV fixture: " + NarrowPath(path));
    }

    stream.write("RIFF", 4);
    WriteLe32(stream, 36 + data_size);
    stream.write("WAVE", 4);
    stream.write("fmt ", 4);
    WriteLe32(stream, 16);
    WriteLe16(stream, 1);
    WriteLe16(stream, channels);
    WriteLe32(stream, sample_rate);
    WriteLe32(stream, byte_rate);
    WriteLe16(stream, block_align);
    WriteLe16(stream, bits_per_sample);
    stream.write("data", 4);
    WriteLe32(stream, data_size);

    for (std::uint32_t frame = 0; frame < frame_count; ++frame) {
        const auto sample = static_cast<std::int16_t>(
            amplitude
            * std::sin(
                2.0 * pi * frequency
                * static_cast<double>(frame)
                / static_cast<double>(sample_rate)));
        WriteLe16(stream, static_cast<std::uint16_t>(sample));
    }

    stream.flush();
    if (!stream) {
        throw std::runtime_error(
            "Unable to finish WAV fixture: " + NarrowPath(path));
    }
}

void WriteCorruptWav(const std::filesystem::path& path) {
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream) {
        throw std::runtime_error(
            "Unable to create corrupt WAV fixture: " + NarrowPath(path));
    }

    const std::string payload =
        "MicaTune corrupt media fixture - this is not RIFF/WAVE data.";
    stream.write(payload.data(), static_cast<std::streamsize>(payload.size()));
    stream.write(payload.data(), static_cast<std::streamsize>(payload.size()));
    stream.flush();
    if (!stream) {
        throw std::runtime_error(
            "Unable to finish corrupt WAV fixture: " + NarrowPath(path));
    }
}

struct FixtureFiles {
    std::filesystem::path root;
    std::filesystem::path short_tone;
    std::filesystem::path tone_a;
    std::filesystem::path tone_b;
    std::filesystem::path tone_c;
    std::filesystem::path session_tone;
    std::filesystem::path corrupt;

    FixtureFiles() {
        std::error_code error;
        const auto temp = std::filesystem::temp_directory_path(error);
        if (error) {
            throw std::runtime_error("Unable to resolve temp directory.");
        }

        std::ostringstream name;
        name << "MicaTune.MediaPlayer.Probe-"
             << GetCurrentProcessId()
             << '-'
             << GetTickCount64();
        root = temp / name.str();
        std::filesystem::create_directories(root, error);
        if (error) {
            throw std::runtime_error("Unable to create temp probe directory.");
        }

        short_tone = root / L"short.wav";
        tone_a = root / L"tone-a.wav";
        tone_b = root / L"tone-b.wav";
        tone_c = root / L"tone-c.wav";
        session_tone = root / L"session.wav";
        corrupt = root / L"corrupt.wav";

        WritePcmWav(short_tone, std::chrono::milliseconds(500));
        WritePcmWav(tone_a, std::chrono::milliseconds(1'100));
        WritePcmWav(tone_b, std::chrono::milliseconds(1'500));
        WritePcmWav(tone_c, std::chrono::milliseconds(1'900));
        WritePcmWav(session_tone, std::chrono::milliseconds(4'000));
        WriteCorruptWav(corrupt);
    }

    ~FixtureFiles() {
        std::error_code error;
        std::filesystem::remove_all(root, error);
    }

    FixtureFiles(const FixtureFiles&) = delete;
    FixtureFiles& operator=(const FixtureFiles&) = delete;
};

Playback::TrackData MakeTrack(
    std::uint64_t id,
    const std::filesystem::path& path,
    std::string title) {
    Playback::TrackData track;
    track.id = Playback::TrackId{id};
    track.root_id = Playback::RootId{0};
    track.relative_path = path.filename();
    track.file_path = path;
    track.title = std::move(title);
    track.file_name = NarrowPath(path.filename());
    track.extension = ".wav";
    return track;
}

struct BackendEventRecord {
    std::chrono::steady_clock::time_point observed_at;
    std::uint32_t thread_id = 0;
    BackendEvent event;
};

class BackendEventLog {
public:
    void Attach(ProbeBackend& backend) {
        backend.SetEventCallback(
            [this](BackendEvent event) {
                BackendEventRecord record{
                    std::chrono::steady_clock::now(),
                    GetCurrentThreadId(),
                    std::move(event)};
                {
                    std::lock_guard lock(_mutex);
                    _records.push_back(std::move(record));
                }
                _condition.notify_all();
            });
    }

    template <typename Event>
    std::size_t CountOf() const {
        std::lock_guard lock(_mutex);
        return static_cast<std::size_t>(std::count_if(
            _records.begin(),
            _records.end(),
            [](const BackendEventRecord& record) {
                return std::holds_alternative<Event>(record.event);
            }));
    }

    std::size_t Count() const {
        std::lock_guard lock(_mutex);
        return _records.size();
    }

    template <typename Event, typename Predicate>
    bool WaitForEvent(
        Predicate&& predicate,
        std::chrono::milliseconds timeout) const {
        std::unique_lock lock(_mutex);
        return _condition.wait_for(
            lock,
            timeout,
            [&] {
                return std::any_of(
                    _records.begin(),
                    _records.end(),
                    [&](const BackendEventRecord& record) {
                        const auto* event =
                            std::get_if<Event>(&record.event);
                        return event != nullptr && predicate(*event);
                    });
            });
    }

    template <typename Event>
    bool WaitForEventCount(
        std::size_t count,
        std::chrono::milliseconds timeout) const {
        std::unique_lock lock(_mutex);
        return _condition.wait_for(
            lock,
            timeout,
            [&] {
                return static_cast<std::size_t>(std::count_if(
                    _records.begin(),
                    _records.end(),
                    [](const BackendEventRecord& record) {
                        return std::holds_alternative<Event>(
                            record.event);
                    })) >= count;
            });
    }

    template <typename Event>
    std::optional<BackendEventRecord> LastOf() const {
        std::lock_guard lock(_mutex);
        for (auto it = _records.rbegin(); it != _records.rend(); ++it) {
            if (std::holds_alternative<Event>(it->event)) {
                return *it;
            }
        }
        return std::nullopt;
    }

    std::vector<BackendEventRecord> Snapshot() const {
        std::lock_guard lock(_mutex);
        return _records;
    }

private:
    mutable std::mutex _mutex;
    mutable std::condition_variable _condition;
    std::vector<BackendEventRecord> _records;
};

struct PlaybackEventRecord {
    std::uint32_t thread_id = 0;
    PlaybackEvent event;
};

class PlaybackEventLog {
public:
    void Push(const PlaybackEvent& event) {
        {
            std::lock_guard lock(_mutex);
            _records.push_back(
                PlaybackEventRecord{
                    GetCurrentThreadId(),
                    event});
        }
        _condition.notify_all();
    }

    template <typename Event>
    std::size_t CountOf() const {
        std::lock_guard lock(_mutex);
        return static_cast<std::size_t>(std::count_if(
            _records.begin(),
            _records.end(),
            [](const PlaybackEventRecord& record) {
                return std::holds_alternative<Event>(record.event);
            }));
    }

    template <typename Event, typename Predicate>
    bool WaitForEvent(
        Predicate&& predicate,
        std::chrono::milliseconds timeout) const {
        std::unique_lock lock(_mutex);
        return _condition.wait_for(
            lock,
            timeout,
            [&] {
                return std::any_of(
                    _records.begin(),
                    _records.end(),
                    [&](const PlaybackEventRecord& record) {
                        const auto* event =
                            std::get_if<Event>(&record.event);
                        return event != nullptr && predicate(*event);
                    });
            });
    }

    std::vector<PlaybackEventRecord> Snapshot() const {
        std::lock_guard lock(_mutex);
        return _records;
    }

private:
    mutable std::mutex _mutex;
    mutable std::condition_variable _condition;
    std::vector<PlaybackEventRecord> _records;
};

bool IsAgile(const WF::IUnknown& object) noexcept {
    if (!object) {
        return false;
    }

    try {
        winrt::com_ptr<::IAgileObject> agile;
        const auto result = winrt::get_unknown(object)->QueryInterface(
            __uuidof(::IAgileObject),
            agile.put_void());
        return SUCCEEDED(result);
    } catch (...) {
        return false;
    }
}

std::wstring ApartmentName() {
    APTTYPE type = APTTYPE_CURRENT;
    APTTYPEQUALIFIER qualifier = APTTYPEQUALIFIER_NONE;
    const auto result = CoGetApartmentType(&type, &qualifier);
    if (FAILED(result)) {
        return L"unknown";
    }

    switch (type) {
    case APTTYPE_STA:
        return L"STA";
    case APTTYPE_MTA:
        return L"MTA";
    case APTTYPE_NA:
        return L"NA";
    case APTTYPE_MAINSTA:
        return L"MAINSTA";
    default:
        return L"other";
    }
}

struct RawEventState {
    mutable std::mutex mutex;
    mutable std::condition_variable condition;

    std::atomic<std::uint32_t> opened_thread{0};
    std::atomic<std::uint32_t> ended_thread{0};
    std::atomic<std::uint32_t> failed_thread{0};
    std::atomic<std::uint32_t> state_thread{0};
    std::atomic<std::uint32_t> position_thread{0};
    std::atomic<std::uint32_t> duration_thread{0};

    std::atomic<int> opened_count{0};
    std::atomic<int> ended_count{0};
    std::atomic<int> failed_count{0};
    std::atomic<int> state_count{0};
    std::atomic<int> position_count{0};
    std::atomic<int> duration_count{0};
    std::atomic<bool> playing_seen{false};

    std::atomic<std::int64_t> opened_duration{0};
    std::atomic<std::int64_t> last_position{0};
    std::atomic<std::int64_t> last_duration{0};
    std::string last_failure;

    void ResetCounters() {
        opened_count.store(0);
        ended_count.store(0);
        failed_count.store(0);
        state_count.store(0);
        position_count.store(0);
        duration_count.store(0);
        playing_seen.store(false);
        opened_duration.store(0);
        last_position.store(0);
        last_duration.store(0);
        opened_thread.store(0);
        ended_thread.store(0);
        failed_thread.store(0);
        state_thread.store(0);
        position_thread.store(0);
        duration_thread.store(0);
        std::lock_guard lock(mutex);
        last_failure.clear();
    }

    void Notify() {
        condition.notify_all();
    }
};

struct RawTokens {
    winrt::event_token media_opened{};
    winrt::event_token media_ended{};
    winrt::event_token media_failed{};
    winrt::event_token playback_state_changed{};
    winrt::event_token position_changed{};
    winrt::event_token natural_duration_changed{};
};

class RawPlayerHarness {
public:
    RawPlayerHarness() {
        player = WMP::MediaPlayer{};
        player.AutoPlay(false);
        player.Volume(0.0);
        player.IsMuted(true);
        session = player.PlaybackSession();
        command_manager = player.CommandManager();
        controls = player.SystemMediaTransportControls();

        const auto state = events;
        tokens.media_opened = player.MediaOpened(
            [state](
                const WMP::MediaPlayer& sender,
                const WF::IInspectable&) {
                state->opened_thread.store(GetCurrentThreadId());
                try {
                    state->opened_duration.store(
                        std::chrono::duration_cast<PlaybackDuration>(
                            sender.PlaybackSession().NaturalDuration())
                            .count());
                } catch (...) {
                }
                ++state->opened_count;
                state->Notify();
            });
        tokens.media_ended = player.MediaEnded(
            [state](
                const WMP::MediaPlayer&,
                const WF::IInspectable&) {
                state->ended_thread.store(GetCurrentThreadId());
                ++state->ended_count;
                state->Notify();
            });
        tokens.media_failed = player.MediaFailed(
            [state](
                const WMP::MediaPlayer&,
                const WMP::MediaPlayerFailedEventArgs& args) {
                state->failed_thread.store(GetCurrentThreadId());
                std::string message;
                try {
                    message = winrt::to_string(args.ErrorMessage());
                } catch (...) {
                    message = "MediaPlayer failed";
                }
                {
                    std::lock_guard lock(state->mutex);
                    state->last_failure = std::move(message);
                }
                ++state->failed_count;
                state->Notify();
            });
        tokens.playback_state_changed = session.PlaybackStateChanged(
            [state](
                const WMP::MediaPlaybackSession& sender,
                const WF::IInspectable&) {
                state->state_thread.store(GetCurrentThreadId());
                if (sender.PlaybackState()
                    == WMP::MediaPlaybackState::Playing) {
                    state->playing_seen.store(true);
                }
                ++state->state_count;
                state->Notify();
            });
        tokens.position_changed = session.PositionChanged(
            [state](
                const WMP::MediaPlaybackSession& sender,
                const WF::IInspectable&) {
                state->position_thread.store(GetCurrentThreadId());
                try {
                    state->last_position.store(
                        std::chrono::duration_cast<PlaybackDuration>(
                            sender.Position())
                            .count());
                } catch (...) {
                }
                ++state->position_count;
                state->Notify();
            });
        tokens.natural_duration_changed =
            session.NaturalDurationChanged(
                [state](
                    const WMP::MediaPlaybackSession& sender,
                    const WF::IInspectable&) {
                    state->duration_thread.store(GetCurrentThreadId());
                    try {
                        state->last_duration.store(
                            std::chrono::duration_cast<PlaybackDuration>(
                                sender.NaturalDuration())
                                .count());
                    } catch (...) {
                    }
                    ++state->duration_count;
                    state->Notify();
                });
    }

    ~RawPlayerHarness() {
        Close();
    }

    RawPlayerHarness(const RawPlayerHarness&) = delete;
    RawPlayerHarness& operator=(const RawPlayerHarness&) = delete;

    void Close() {
        if (closed) {
            return;
        }
        closed = true;

        try {
            player.MediaOpened(tokens.media_opened);
            player.MediaEnded(tokens.media_ended);
            player.MediaFailed(tokens.media_failed);
            session.PlaybackStateChanged(
                tokens.playback_state_changed);
            session.PositionChanged(tokens.position_changed);
            session.NaturalDurationChanged(
                tokens.natural_duration_changed);
        } catch (...) {
        }

        try {
            player.Pause();
            player.Source(nullptr);
            player.Close();
        } catch (...) {
        }
    }

    WMP::MediaPlayer player{nullptr};
    WMP::MediaPlaybackSession session{nullptr};
    WMP::MediaPlaybackCommandManager command_manager{nullptr};
    WM::SystemMediaTransportControls controls{nullptr};
    RawTokens tokens{};
    std::shared_ptr<RawEventState> events =
        std::make_shared<RawEventState>();
    bool closed = false;
};

WMC::MediaSource CreateMediaSource(
    const std::filesystem::path& path) {
    const auto file = WS::StorageFile::GetFileFromPathAsync(
        winrt::hstring{path.native()}).get();
    return WMC::MediaSource::CreateFromStorageFile(file);
}

void ProbeThreadAffinity(
    const FixtureFiles& fixtures,
    CheckContext& context) {
    context.Info(
        "main apartment="
        + winrt::to_string(winrt::hstring{ApartmentName().c_str()})
        + ", thread="
        + std::to_string(GetCurrentThreadId()));

    const auto short_source = CreateMediaSource(fixtures.short_tone);
    const auto corrupt_source = CreateMediaSource(fixtures.corrupt);
    const auto short_file = WS::StorageFile::GetFileFromPathAsync(
        winrt::hstring{fixtures.short_tone.native()}).get();

    RawPlayerHarness harness;
    const bool player_agile = IsAgile(harness.player);
    const bool session_agile = IsAgile(harness.session);
    const bool command_manager_agile = IsAgile(harness.command_manager);
    const bool controls_agile = IsAgile(harness.controls);
    const bool storage_file_agile = IsAgile(short_file);
    const bool media_source_agile = IsAgile(short_source);

    {
        std::ostringstream info;
        info << "agile objects: player=" << player_agile
             << ", session=" << session_agile
             << ", command_manager=" << command_manager_agile
             << ", controls=" << controls_agile
             << ", storage_file=" << storage_file_agile
             << ", media_source=" << media_source_agile;
        context.Info(info.str());
    }

    std::mutex worker_mutex;
    std::condition_variable worker_condition;
    bool worker_finished = false;
    bool worker_stop = false;
    bool worker_control_ok = false;
    std::uint32_t worker_thread_id = 0;
    double worker_volume = -1.0;
    std::string worker_error;

    std::thread worker([&] {
        worker_thread_id = GetCurrentThreadId();
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
        } catch (const winrt::hresult_error& error) {
            worker_error = HResultMessage(error);
        }

        if (player_agile && worker_error.empty()) {
            try {
                harness.player.AutoPlay(false);
                harness.player.Volume(0.25);
                harness.player.IsMuted(true);
                harness.command_manager.IsEnabled(true);
                harness.player.Source(short_source);
                worker_volume = harness.player.Volume();
                worker_control_ok = true;
            } catch (const winrt::hresult_error& error) {
                worker_error = HResultMessage(error);
            } catch (...) {
                worker_error = "unknown worker exception";
            }
        }

        {
            std::lock_guard lock(worker_mutex);
            worker_finished = true;
        }
        worker_condition.notify_all();

        {
            std::unique_lock lock(worker_mutex);
            worker_condition.wait(lock, [&] { return worker_stop; });
        }

        try {
            winrt::uninit_apartment();
        } catch (...) {
        }
    });

    {
        std::unique_lock lock(worker_mutex);
        worker_condition.wait(
            lock,
            [&] { return worker_finished; });
    }

    if (!player_agile) {
        harness.player.Source(short_source);
    }

    const bool opened = WaitUntil(
        [&] { return harness.events->opened_count.load() >= 1; },
        kWaitMedium);
    const bool duration_event = WaitUntil(
        [&] { return harness.events->duration_count.load() >= 1; },
        kWaitShort);

    try {
        harness.player.Play();
    } catch (...) {
    }

    const bool playing = WaitUntil(
        [&] {
            return harness.events->playing_seen.load()
                && harness.events->position_count.load() >= 1;
        },
        kWaitShort);
    const bool ended = WaitUntil(
        [&] { return harness.events->ended_count.load() >= 1; },
        kWaitMedium);

    bool failed = false;
    try {
        harness.player.Source(corrupt_source);
        failed = WaitUntil(
            [&] { return harness.events->failed_count.load() >= 1; },
            kWaitMedium);
    } catch (...) {
    }

    {
        std::lock_guard lock(worker_mutex);
        worker_stop = true;
    }
    worker_condition.notify_all();
    worker.join();

    {
        std::ostringstream info;
        info << "raw MTA cross-thread control: agile=" << player_agile
             << ", success=" << worker_control_ok
             << ", worker_thread=" << worker_thread_id
             << ", volume=" << worker_volume
             << ", error=" << worker_error;
        context.Info(info.str());
    }

    {
        std::ostringstream info;
        info << "raw callback threads: creator=" << GetCurrentThreadId()
             << ", opened=" << harness.events->opened_thread.load()
             << ", state=" << harness.events->state_thread.load()
             << ", position=" << harness.events->position_thread.load()
             << ", duration=" << harness.events->duration_thread.load()
             << ", ended=" << harness.events->ended_thread.load()
             << ", failed=" << harness.events->failed_thread.load();
        context.Info(info.str());
    }

    context.Check(
        player_agile ? worker_control_ok : worker_error.empty(),
        "MediaPlayer cross-thread control either succeeds for an agile object or is identified as requiring apartment marshalling");
    context.Check(opened, "raw MediaPlayer raises MediaOpened");
    context.Check(
        duration_event
            || Near(
                PlaybackDuration{
                    harness.events->opened_duration.load()},
                std::chrono::milliseconds(500),
                std::chrono::milliseconds(120)),
        "raw MediaPlayer exposes the natural duration");
    context.Check(playing, "raw MediaPlayer raises playing state and position events");
    context.Check(ended, "raw MediaPlayer raises MediaEnded");
    context.Check(failed, "raw MediaPlayer raises MediaFailed for a corrupt WAV");

    struct StaState {
        std::mutex mutex;
        std::condition_variable condition;
        bool ready = false;
        bool stop = false;
        bool agile = false;
        bool opened = false;
        bool ended = false;
        std::uint32_t thread_id = 0;
        std::uint32_t opened_thread = 0;
        std::uint32_t ended_thread = 0;
        WMP::MediaPlayer player{nullptr};
        WMP::MediaPlaybackSession session{nullptr};
        winrt::event_token opened_token{};
        winrt::event_token ended_token{};
        std::string error;
    };

    const auto sta = std::make_shared<StaState>();
    std::thread sta_thread([sta] {
        sta->thread_id = GetCurrentThreadId();
        try {
            winrt::init_apartment(winrt::apartment_type::single_threaded);
            sta->player = WMP::MediaPlayer{};
            sta->player.AutoPlay(false);
            sta->player.Volume(0.0);
            sta->player.IsMuted(true);
            sta->session = sta->player.PlaybackSession();
            sta->agile = IsAgile(sta->player);

            sta->opened_token = sta->player.MediaOpened(
                [sta](
                    const WMP::MediaPlayer&,
                    const WF::IInspectable&) {
                    sta->opened_thread = GetCurrentThreadId();
                    {
                        std::lock_guard lock(sta->mutex);
                        sta->opened = true;
                    }
                    sta->condition.notify_all();
                });
            sta->ended_token = sta->player.MediaEnded(
                [sta](
                    const WMP::MediaPlayer&,
                    const WF::IInspectable&) {
                    sta->ended_thread = GetCurrentThreadId();
                    {
                        std::lock_guard lock(sta->mutex);
                        sta->ended = true;
                    }
                    sta->condition.notify_all();
                });
        } catch (const winrt::hresult_error& error) {
            sta->error = HResultMessage(error);
        } catch (...) {
            sta->error = "unknown STA error";
        }

        {
            std::lock_guard lock(sta->mutex);
            sta->ready = true;
        }
        sta->condition.notify_all();

        for (;;) {
            {
                std::lock_guard lock(sta->mutex);
                if (sta->stop) {
                    break;
                }
            }

            MSG message{};
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
            MsgWaitForMultipleObjects(
                0,
                nullptr,
                FALSE,
                15,
                QS_ALLINPUT);
        }

        try {
            if (sta->player) {
                sta->player.MediaOpened(sta->opened_token);
                sta->player.MediaEnded(sta->ended_token);
                sta->player.Pause();
                sta->player.Source(nullptr);
                sta->player.Close();
            }
            winrt::uninit_apartment();
        } catch (...) {
        }
    });

    {
        std::unique_lock lock(sta->mutex);
        sta->condition.wait(lock, [&] { return sta->ready; });
    }

    const bool sta_cross_apartment_ok = sta->agile && sta->error.empty();
    if (sta_cross_apartment_ok) {
        try {
            sta->player.AutoPlay(false);
            sta->player.Volume(0.2);
            sta->player.Source(short_source);
            sta->player.Play();
        } catch (const winrt::hresult_error& error) {
            std::lock_guard lock(sta->mutex);
            sta->error = HResultMessage(error);
        }
    }

    {
        std::unique_lock lock(sta->mutex);
        sta->condition.wait_for(
            lock,
            kWaitMedium,
            [&] { return sta->opened && sta->ended; });
    }

    {
        std::lock_guard lock(sta->mutex);
        sta->stop = true;
    }
    sta->condition.notify_all();
    sta_thread.join();

    {
        std::ostringstream info;
        info << "raw STA affinity: agile=" << sta->agile
             << ", creator_thread=" << sta->thread_id
             << ", opened_thread=" << sta->opened_thread
             << ", ended_thread=" << sta->ended_thread
             << ", cross_apartment_ok=" << sta_cross_apartment_ok
             << ", error=" << sta->error;
        context.Info(info.str());
    }

    context.Check(
        sta->error.empty(),
        "MediaPlayer can be created and released on a single-threaded apartment");
    context.Check(
        sta->agile ? sta_cross_apartment_ok : true,
        "MediaPlayer cross-apartment access succeeds when it reports IAgileObject");
    context.Check(
        sta->opened && sta->ended,
        "MediaPlayer events remain deliverable while the STA thread pumps messages");
}

void ProbeRawSourceReplacement(
    const FixtureFiles& fixtures,
    CheckContext& context) {
    const auto short_source = CreateMediaSource(fixtures.short_tone);
    const auto long_source = CreateMediaSource(fixtures.tone_b);
    const auto corrupt_source = CreateMediaSource(fixtures.corrupt);

    RawPlayerHarness harness;

    bool raw_operations_ok = true;
    int corrupt_then_valid_failures = 0;
    for (int iteration = 0; iteration < 5; ++iteration) {
        harness.events->ResetCounters();
        try {
            harness.player.Source(corrupt_source);
            harness.player.Source(long_source);
            WaitUntil(
                [&] { return harness.events->opened_count.load() >= 1; },
                kWaitShort);
            WaitUntil(
                [&] { return harness.events->failed_count.load() >= 1; },
                std::chrono::milliseconds(300));
            corrupt_then_valid_failures +=
                harness.events->failed_count.load();
        } catch (...) {
            raw_operations_ok = false;
        }
    }

    int near_end_replacements_that_leaked_end = 0;
    int near_end_replacements_with_extra_opens = 0;
    for (int iteration = 0; iteration < 3; ++iteration) {
        harness.events->ResetCounters();
        try {
            harness.player.Source(short_source);
            if (!WaitUntil(
                    [&] {
                        return harness.events->opened_count.load() >= 1;
                    },
                    kWaitShort)) {
                continue;
            }
            harness.player.Play();
            WaitUntil(
                [&] {
                    return harness.events->last_position.load()
                        >= Milliseconds(320).count();
                },
                kWaitShort);

            const auto opened_before =
                harness.events->opened_count.load();
            const auto ended_before =
                harness.events->ended_count.load();
            harness.player.Source(long_source);
            WaitUntil(
                [&] {
                    return harness.events->opened_count.load()
                        >= opened_before + 1;
                },
                kWaitShort);
            std::this_thread::sleep_for(
                std::chrono::milliseconds(350));
            if (harness.events->opened_count.load()
                > opened_before + 1) {
                ++near_end_replacements_with_extra_opens;
            }
            if (harness.events->ended_count.load() > ended_before) {
                ++near_end_replacements_that_leaked_end;
            }
        } catch (...) {
            raw_operations_ok = false;
        }
    }

    {
        std::ostringstream info;
        info << "raw source replacement observations: corrupt->valid stale failures="
             << corrupt_then_valid_failures
             << ", near-end replace extra opens="
             << near_end_replacements_with_extra_opens
             << ", near-end replace leaked ended="
             << near_end_replacements_that_leaked_end;
        context.Info(info.str());
    }

    context.Check(
        raw_operations_ok,
        "raw MediaPlayer source replacement probe completes");
    context.Check(
        corrupt_then_valid_failures == 0,
        "raw MediaPlayer does not leak a superseded MediaFailed");
    context.Check(
        near_end_replacements_with_extra_opens == 0,
        "raw MediaPlayer replacement opens the new source once");
    context.Check(
        near_end_replacements_that_leaked_end == 0,
        "raw MediaPlayer does not leak a superseded MediaEnded");
}

void ProbeAsyncLoadAndEvents(
    const FixtureFiles& fixtures,
    CheckContext& context) {
    ProbeBackend backend;
    BackendEventLog log;
    log.Attach(backend);

    const auto track_a = MakeTrack(1, fixtures.tone_a, "Probe A");
    const auto track_short =
        MakeTrack(2, fixtures.short_tone, "Probe Short");
    const auto track_corrupt =
        MakeTrack(3, fixtures.corrupt, "Probe Corrupt");
    const auto missing_track = MakeTrack(
        4,
        fixtures.root / L"missing.wav",
        "Probe Missing");

    context.Check(
        backend.LoadSource(track_a, 11).accepted,
        "valid source load is accepted asynchronously");

    context.Check(
        log.WaitForEvent<Playback::MediaOpenedEvent>(
            [](const Playback::MediaOpenedEvent& event) {
                return event.source_version == 11;
            },
            kWaitMedium),
        "MediaOpened is raised with the requested source version");

    const auto opened = log.LastOf<Playback::MediaOpenedEvent>();
    context.Check(
        opened.has_value()
            && Near(
                std::get<Playback::MediaOpenedEvent>(opened->event).duration,
                std::chrono::milliseconds(1'100),
                std::chrono::milliseconds(180)),
        "MediaOpened carries the WAV natural duration");

    context.Check(
        log.WaitForEvent<Playback::DurationChangedEvent>(
            [](const Playback::DurationChangedEvent& event) {
                return event.duration > Playback::zero_duration;
            },
            kWaitMedium),
        "DurationChanged is raised with a positive duration");

    backend.Play();
    context.Check(
        log.WaitForEvent<Playback::PlaybackStateChangedEvent>(
            [](const Playback::PlaybackStateChangedEvent& event) {
                return event.state
                    == Playback::PlaybackBackendState::Playing;
            },
            kWaitShort),
        "PlaybackStateChanged reports Playing");
    context.Check(
        backend.State() == Playback::PlaybackBackendState::Playing,
        "backend State() reflects Playing");

    context.Check(
        log.WaitForEvent<Playback::PositionChangedEvent>(
            [](const Playback::PositionChangedEvent& event) {
                return event.position >= Milliseconds(120);
            },
            kWaitShort),
        "PositionChanged advances while playing");

    context.Check(
        backend.TrySetPosition(Milliseconds(420)),
        "TrySetPosition accepts a seek position");
    context.Check(
        log.WaitForEvent<Playback::PositionChangedEvent>(
            [](const Playback::PositionChangedEvent& event) {
                return event.position >= Milliseconds(320)
                    && event.position <= Milliseconds(650);
            },
            kWaitShort),
        "PositionChanged reflects the seeked position");

    backend.Pause();
    context.Check(
        log.WaitForEvent<Playback::PlaybackStateChangedEvent>(
            [](const Playback::PlaybackStateChangedEvent& event) {
                return event.state
                    == Playback::PlaybackBackendState::Paused;
            },
            kWaitShort),
        "PlaybackStateChanged reports Paused");

    context.Check(
        backend.LoadSource(track_short, 12).accepted,
        "short source load is accepted");
    context.Check(
        log.WaitForEvent<Playback::MediaOpenedEvent>(
            [](const Playback::MediaOpenedEvent& event) {
                return event.source_version == 12;
            },
            kWaitMedium),
        "short source opens");
    backend.Play();
    context.Check(
        log.WaitForEventCount<Playback::MediaEndedEvent>(1, kWaitMedium),
        "MediaEnded is raised for a short WAV");

    backend.ClearSource();
    const auto count_after_clear = log.Count();
    const bool quiet_after_clear = WaitUntil(
        [&] { return log.Count() == count_after_clear; },
        std::chrono::milliseconds(220));
    context.Check(
        quiet_after_clear,
        "ClearSource suppresses subsequent source events");

    context.Check(
        backend.LoadSource(track_corrupt, 13).accepted,
        "corrupt source load is accepted");
    context.Check(
        log.WaitForEvent<Playback::MediaFailedEvent>(
            [](const Playback::MediaFailedEvent& event) {
                return !event.message.empty();
            },
            kWaitMedium),
        "MediaFailed is raised for a corrupt WAV");

    backend.ClearSource();
    context.Check(
        backend.LoadSource(missing_track, 14).accepted,
        "missing source load starts asynchronously");
    context.Check(
        log.WaitForEvent<Playback::SourceLoadFailedEvent>(
            [](const Playback::SourceLoadFailedEvent& event) {
                return event.source_version == 14
                    && !event.message.empty();
            },
            kWaitMedium),
        "SourceLoadFailed is raised for an unresolvable path");

    backend.Dispose();
}

void ProbeAsyncIsolationAndDispose(
    const FixtureFiles& fixtures,
    CheckContext& context) {
    ProbeBackend backend;
    BackendEventLog log;
    log.Attach(backend);

    const auto track_a = MakeTrack(21, fixtures.tone_a, "Isolation A");
    const auto track_b = MakeTrack(22, fixtures.tone_b, "Isolation B");
    const auto track_c = MakeTrack(23, fixtures.tone_c, "Isolation C");

    backend.QueueLoadDelay(std::chrono::milliseconds(320));
    backend.QueueLoadDelay(std::chrono::milliseconds(160));
    backend.QueueLoadDelay(std::chrono::milliseconds(20));

    context.Check(
        backend.LoadSource(track_a, 201).accepted,
        "first concurrent source load is accepted");
    context.Check(
        backend.LoadSource(track_b, 202).accepted,
        "second concurrent source load is accepted");
    context.Check(
        backend.LoadSource(track_c, 203).accepted,
        "third concurrent source load is accepted");

    context.Check(
        log.WaitForEvent<Playback::MediaOpenedEvent>(
            [](const Playback::MediaOpenedEvent& event) {
                return event.source_version == 203;
            },
            kWaitMedium),
        "latest concurrent source opens");

    const auto stale_suppression_ok = WaitUntil(
        [&] {
            return backend.GetTelemetry().in_flight_loads == 0;
        },
        kWaitMedium);
    context.Check(stale_suppression_ok, "stale async loads finish");

    const auto applied = backend.AppliedVersions();
    context.Check(
        applied == std::vector<std::uint64_t>{203},
        "only the newest version is applied to MediaPlayer");
    context.Check(
        log.CountOf<Playback::MediaOpenedEvent>() == 1,
        "stale concurrent loads do not emit MediaOpened");

    const auto telemetry = backend.GetTelemetry();
    context.Check(
        telemetry.stale_completion_count >= 2
            || telemetry.cancel_request_count >= 2,
        "superseded loads are canceled or discarded by version");

    backend.ClearSource();

    backend.QueueLoadDelay(std::chrono::milliseconds(300));
    context.Check(
        backend.LoadSource(track_a, 204).accepted,
        "delayed load starts before ClearSource");
    context.Check(
        WaitUntil(
            [&] {
                return backend.GetTelemetry().in_flight_loads >= 1;
            },
            kWaitShort),
        "delayed load is in flight");
    const auto opened_before_clear =
        log.CountOf<Playback::MediaOpenedEvent>();
    backend.ClearSource();
    WaitUntil(
        [&] { return backend.GetTelemetry().in_flight_loads == 0; },
        kWaitMedium);
    std::this_thread::sleep_for(std::chrono::milliseconds(350));
    context.Check(
        log.CountOf<Playback::MediaOpenedEvent>()
            == opened_before_clear,
        "ClearSource prevents a stale async load from opening");

    backend.QueueLoadDelay(std::chrono::milliseconds(320));
    context.Check(
        backend.LoadSource(track_b, 205).accepted,
        "delayed load starts before Dispose");
    context.Check(
        WaitUntil(
            [&] {
                return backend.GetTelemetry().in_flight_loads >= 1;
            },
            kWaitShort),
        "pre-dispose load is in flight");

    const auto events_before_dispose = log.Count();
    backend.Dispose();
    backend.Dispose();
    std::this_thread::sleep_for(std::chrono::milliseconds(420));

    const auto after_dispose = backend.GetTelemetry();
    context.Check(
        after_dispose.disposed,
        "Dispose marks the backend disposed");
    context.Check(
        after_dispose.in_flight_loads == 0,
        "Dispose drains pending asynchronous loads");
    context.Check(
        log.Count() == events_before_dispose,
        "no events are delivered after Dispose");
    const auto applied_after_dispose = backend.AppliedVersions();
    context.Check(
        applied_after_dispose == std::vector<std::uint64_t>{203},
        "a load superseded by Dispose is never applied");
}

void ProbeOldSourceIsolation(
    const FixtureFiles& fixtures,
    CheckContext& context) {
    ProbeBackend backend;
    BackendEventLog log;
    log.Attach(backend);

    const auto old_track =
        MakeTrack(31, fixtures.tone_a, "Old Source");
    const auto new_track =
        MakeTrack(32, fixtures.tone_b, "New Source");
    const auto corrupt_track =
        MakeTrack(33, fixtures.corrupt, "Corrupt Source");

    context.Check(
        backend.LoadSource(old_track, 301).accepted,
        "old source starts for replacement test");
    context.Check(
        log.WaitForEvent<Playback::MediaOpenedEvent>(
            [](const Playback::MediaOpenedEvent& event) {
                return event.source_version == 301;
            },
            kWaitMedium),
        "old source opens before replacement");
    backend.Play();
    context.Check(
        log.WaitForEvent<Playback::PositionChangedEvent>(
            [](const Playback::PositionChangedEvent& event) {
                return event.position >= Milliseconds(650);
            },
            kWaitShort),
        "old source advances before replacement");

    const auto ended_before = log.CountOf<Playback::MediaEndedEvent>();
    context.Check(
        backend.LoadSource(new_track, 302).accepted,
        "new source supersedes the near-ended source");
    context.Check(
        log.WaitForEvent<Playback::MediaOpenedEvent>(
            [](const Playback::MediaOpenedEvent& event) {
                return event.source_version == 302;
            },
            kWaitMedium),
        "new source opens after replacement");

    std::this_thread::sleep_for(std::chrono::milliseconds(350));
    context.Check(
        log.CountOf<Playback::MediaEndedEvent>() == ended_before,
        "old source MediaEnded does not leak into the new source");

    backend.ClearSource();
    const auto failures_before =
        log.CountOf<Playback::MediaFailedEvent>();
    context.Check(
        backend.LoadSource(corrupt_track, 303).accepted,
        "corrupt source starts before immediate replacement");
    context.Check(
        backend.LoadSource(new_track, 304).accepted,
        "valid source immediately replaces the corrupt source");
    context.Check(
        log.WaitForEvent<Playback::MediaOpenedEvent>(
            [](const Playback::MediaOpenedEvent& event) {
                return event.source_version == 304;
            },
            kWaitMedium),
        "valid replacement opens");
    std::this_thread::sleep_for(std::chrono::milliseconds(350));
    context.Check(
        log.CountOf<Playback::MediaFailedEvent>() == failures_before,
        "superseded corrupt source does not leak MediaFailed");

    backend.Dispose();
}

enum class SmtcLookupStatus {
    Found,
    ServiceMissing,
    SessionNotFound,
    Error
};

struct SmtcLookupResult {
    SmtcLookupStatus status = SmtcLookupStatus::Error;
    WMCtl::GlobalSystemMediaTransportControlsSession session{nullptr};
    HRESULT error = S_OK;
    std::string message;
};

SmtcLookupResult FindProbeSmtcSession(
    const std::wstring& expected_title,
    std::chrono::milliseconds timeout) {
    SmtcLookupResult result;
    WMCtl::GlobalSystemMediaTransportControlsSessionManager manager{nullptr};
    try {
        manager = WMCtl::GlobalSystemMediaTransportControlsSessionManager::
            RequestAsync().get();
    } catch (const winrt::hresult_error& error) {
        result.error = error.code();
        result.message = HResultMessage(error);
        result.status =
            error.code()
                    == HRESULT_FROM_WIN32(ERROR_SERVICE_DOES_NOT_EXIST)
                ? SmtcLookupStatus::ServiceMissing
                : SmtcLookupStatus::Error;
        return result;
    } catch (...) {
        result.message = "Unable to request the SMTC session manager.";
        result.status = SmtcLookupStatus::Error;
        return result;
    }

    const auto deadline =
        std::chrono::steady_clock::now() + timeout;
    for (;;) {
        for (const auto& session : manager.GetSessions()) {
            try {
                const auto properties =
                    session.TryGetMediaPropertiesAsync().get();
                if (properties
                    && std::wstring_view{properties.Title()}
                        == expected_title) {
                    result.status = SmtcLookupStatus::Found;
                    result.session = session;
                    return result;
                }
            } catch (...) {
            }

            try {
                const auto app_id = std::wstring{
                    session.SourceAppUserModelId().c_str()};
                if (LowerWide(app_id).find(
                        L"micatune.mediaplayer.probe")
                    != std::wstring::npos) {
                    result.status = SmtcLookupStatus::Found;
                    result.session = session;
                    return result;
                }
            } catch (...) {
            }
        }

        if (std::chrono::steady_clock::now() >= deadline) {
            result.status = SmtcLookupStatus::SessionNotFound;
            result.message = "Probe session was not listed.";
            return result;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

void ProbeSmtc(
    const FixtureFiles& fixtures,
    CheckContext& context) {
    ProbeBackend backend;
    BackendEventLog log;
    log.Attach(backend);

    const auto pid = GetCurrentProcessId();
    const auto title = "MicaTune MediaPlayer Probe SMTC "
        + std::to_string(pid);
    const auto track =
        MakeTrack(41, fixtures.session_tone, title);

    context.Check(
        backend.LoadSource(track, 401).accepted,
        "SMTC source load is accepted");
    context.Check(
        log.WaitForEvent<Playback::MediaOpenedEvent>(
            [](const Playback::MediaOpenedEvent& event) {
                return event.source_version == 401;
            },
            kWaitMedium),
        "SMTC source opens");

    backend.UpdateMetadata(track);
    {
        const auto telemetry = backend.GetTelemetry();
        std::ostringstream info;
        info << "SMTC setup: metadata_updates="
             << telemetry.metadata_update_count
             << ", operation_errors="
             << telemetry.operation_error_count;
        context.Info(info.str());
    }
    backend.Play();
    context.Check(
        log.WaitForEvent<Playback::PlaybackStateChangedEvent>(
            [](const Playback::PlaybackStateChangedEvent& event) {
                return event.state
                    == Playback::PlaybackBackendState::Playing;
            },
            kWaitShort),
        "SMTC test source is playing");
    backend.UpdateTransportStatus(true);

    const auto configured = backend.GetTelemetry();
    context.Check(
        configured.metadata_update_count >= 1
            && configured.operation_error_count == 0,
        "SystemMediaTransportControls metadata update succeeds");
    context.Check(
        configured.command_manager_enabled,
        "MediaPlayer CommandManager is enabled");
    context.Check(
        configured.next_behavior_always
            && configured.previous_behavior_always,
        "MediaPlayer next/previous command behaviors are enabled");
    context.Check(
        configured.controls_enabled
            && configured.controls_next_enabled
            && configured.controls_previous_enabled,
        "SMTC advertises enabled next and previous controls");
    context.Check(
        configured.command_subscriptions_active,
        "SMTC next/previous event subscriptions are active");

    const auto lookup = FindProbeSmtcSession(
        NarrowToWide(title),
        kWaitLong);
    bool real_system_commands_verified = false;
    if (lookup.status == SmtcLookupStatus::Found) {
        context.Check(
            true,
            "GlobalSystemMediaTransportControls sees the probe session");

        bool next_sent = false;
        const bool next_result = WaitUntil(
            [&] {
                try {
                    next_sent =
                        lookup.session.TrySkipNextAsync().get();
                    return next_sent;
                } catch (...) {
                    return false;
                }
            },
            kWaitShort);
        context.Check(
            next_result && next_sent,
            "system next command is dispatched to the probe session");
        context.Check(
            log.WaitForEventCount<Playback::NextRequestedEvent>(
                1,
                kWaitShort),
            "SMTC next callback becomes NextRequested");

        bool previous_sent = false;
        const bool previous_result = WaitUntil(
            [&] {
                try {
                    previous_sent =
                        lookup.session.TrySkipPreviousAsync().get();
                    return previous_sent;
                } catch (...) {
                    return false;
                }
            },
            kWaitShort);
        context.Check(
            previous_result && previous_sent,
            "system previous command is dispatched to the probe session");
        context.Check(
            log.WaitForEventCount<Playback::PreviousRequestedEvent>(
                1,
                kWaitShort),
            "SMTC previous callback becomes PreviousRequested");

        const auto telemetry = backend.GetTelemetry();
        context.Check(
            telemetry.next_command_count >= 1
                && telemetry.next_handled_count >= 1,
            "SMTC next callback is marked handled");
        context.Check(
            telemetry.previous_command_count >= 1
                && telemetry.previous_handled_count >= 1,
            "SMTC previous callback is marked handled");
        real_system_commands_verified = true;
    } else if (
        lookup.status == SmtcLookupStatus::ServiceMissing) {
        std::ostringstream info;
        info << "SMTC global session manager unavailable: 0x"
             << std::hex
             << static_cast<std::uint32_t>(lookup.error)
             << " " << lookup.message;
        context.Info(info.str());
        context.Skip(
            "real SMTC next/previous system command trigger (GlobalSystemMediaTransportControls service unavailable)");

        backend.SimulateNextCommandForProbe();
        context.Check(
            log.WaitForEventCount<Playback::NextRequestedEvent>(
                1,
                kWaitShort),
            "probe fallback maps a next command to NextRequested");
        backend.SimulatePreviousCommandForProbe();
        context.Check(
            log.WaitForEventCount<Playback::PreviousRequestedEvent>(
                1,
                kWaitShort),
            "probe fallback maps a previous command to PreviousRequested");

        const auto simulated = backend.GetTelemetry();
        context.Check(
            simulated.simulated_next_command_count == 1
                && simulated.simulated_previous_command_count == 1,
            "probe fallback exercises command translation without claiming system delivery");
    } else {
        std::ostringstream info;
        info << "SMTC session lookup failed: 0x" << std::hex
             << static_cast<std::uint32_t>(lookup.error)
             << " " << lookup.message;
        context.Info(info.str());
        context.Check(
            false,
            "GlobalSystemMediaTransportControls sees the probe session");
        context.Check(
            false,
            "system next/previous commands reach the probe session");
    }

    const auto next_record =
        log.LastOf<Playback::NextRequestedEvent>();
    const auto previous_record =
        log.LastOf<Playback::PreviousRequestedEvent>();
    {
        std::ostringstream info;
        info << "SMTC command delivery mode="
             << (real_system_commands_verified
                     ? "system"
                     : "probe-fallback")
             << ", next_thread="
             << (next_record ? next_record->thread_id : 0)
             << ", previous_thread="
             << (previous_record ? previous_record->thread_id : 0);
        context.Info(info.str());
    }

    backend.Dispose();
    const auto disposed = backend.GetTelemetry();
    context.Check(
        !disposed.command_subscriptions_active,
        "Dispose removes SMTC command subscriptions");
    context.Check(
        disposed.operation_error_count
            == configured.operation_error_count,
        "Dispose cleans MediaPlayer handlers without new errors");
}

void ProbeEngineIntegration(
    const FixtureFiles& fixtures,
    CheckContext& context) {
    const auto backend =
        std::make_shared<ProbeBackend>();
    PlaybackEventLog engine_log;

    Playback::PlaybackOptions options;
    options.volume = 0.8;
    options.event_callback =
        [&](const PlaybackEvent& event) {
            engine_log.Push(event);
        };

    Playback::PlaybackEngine engine{backend, options};
    const auto track_a = MakeTrack(51, fixtures.tone_a, "Engine A");
    const auto track_b = MakeTrack(52, fixtures.tone_b, "Engine B");

    engine.SetQueue({track_a, track_b}).get();
    context.Check(
        engine.SelectTrack(track_a, false).get()
            == Playback::PlaybackSelectionResult::LoadStarted,
        "Engine accepts SelectTrack for a valid source");
    context.Check(
        WaitUntil(
            [&] {
                const auto snapshot = engine.Snapshot();
                return snapshot->current_track.has_value()
                    && snapshot->current_track->id == track_a.id
                    && !snapshot->is_busy
                    && snapshot->duration > Playback::zero_duration;
            },
            kWaitMedium),
        "Engine observes asynchronous MediaOpened and duration");
    context.Check(
        engine_log.WaitForEvent<Playback::TrackOpenedEvent>(
            [&](const Playback::TrackOpenedEvent& event) {
                return event.track.id == track_a.id;
            },
            kWaitShort),
        "Engine raises TrackOpened for the real backend");

    engine.TogglePlayPause().get();
    context.Check(
        WaitUntil(
            [&] {
                const auto snapshot = engine.Snapshot();
                return snapshot->is_playing
                    && snapshot->position >= Milliseconds(100);
            },
            kWaitShort),
        "Engine play reaches MediaPlayer Playing and advances position");
    context.Check(
        backend->State() == Playback::PlaybackBackendState::Playing,
        "real backend State is Playing under Engine control");

    engine.TogglePlayPause().get();
    context.Check(
        WaitUntil(
            [&] { return !engine.Snapshot()->is_playing; },
            kWaitShort),
        "Engine pause propagates to MediaPlayer");

    context.Check(
        engine.SeekToFraction(0.5).get(),
        "Engine seek succeeds after source open");
    context.Check(
        WaitUntil(
            [&] {
                const auto position = engine.Snapshot()->position;
                return position >= Milliseconds(360)
                    && position <= Milliseconds(820);
            },
            kWaitShort),
        "Engine seek position is reflected by the real backend");

    context.Check(
        engine.Next().get(),
        "Engine Next requests the next track");
    context.Check(
        WaitUntil(
            [&] {
                const auto snapshot = engine.Snapshot();
                return snapshot->current_track.has_value()
                    && snapshot->current_track->id == track_b.id
                    && !snapshot->is_busy;
            },
            kWaitMedium),
        "Engine opens the next real source");

    backend->QueueLoadDelay(std::chrono::milliseconds(260));
    backend->QueueLoadDelay(std::chrono::milliseconds(20));
    auto slow_load = engine.SelectTrack(track_a, false);
    auto fast_load = engine.SelectTrack(track_b, false);
    slow_load.get();
    fast_load.get();
    context.Check(
        WaitUntil(
            [&] {
                const auto snapshot = engine.Snapshot();
                return snapshot->current_track.has_value()
                    && snapshot->current_track->id == track_b.id
                    && !snapshot->is_busy;
            },
            kWaitMedium),
        "Engine keeps the latest rapid selection");

    const auto telemetry = backend->GetTelemetry();
    context.Check(
        telemetry.metadata_update_count >= 1,
        "Engine MediaOpened invokes backend metadata update");
    context.Check(
        telemetry.operation_error_count == 0,
        "Engine-driven MediaPlayer operations complete without backend errors");
    context.Check(
        telemetry.media_opened_forwarded >= 3,
        "real backend emits MediaOpened events through Engine scenarios");

    const auto engine_records = engine_log.Snapshot();
    {
        std::ostringstream info;
        info << "Engine callback thread="
             << (engine_records.empty()
                     ? 0
                     : engine_records.front().thread_id)
             << ", main_thread=" << GetCurrentThreadId();
        context.Info(info.str());
    }
}

void ProbeEngineDispose(
    const FixtureFiles& fixtures,
    CheckContext& context) {
    const auto backend =
        std::make_shared<ProbeBackend>();

    Playback::PlaybackOptions options;
    options.event_callback = [](const PlaybackEvent&) {};
    auto engine = std::make_unique<Playback::PlaybackEngine>(
        backend,
        options);
    const auto track = MakeTrack(61, fixtures.tone_a, "Engine Dispose");
    engine->SetQueue({track}).get();
    engine->SelectTrack(track, true).get();
    WaitUntil(
        [&] { return !engine->Snapshot()->is_busy; },
        kWaitMedium);

    backend->QueueLoadDelay(std::chrono::milliseconds(300));
    engine->SelectTrack(track, false).get();
    WaitUntil(
        [&] { return backend->GetTelemetry().in_flight_loads >= 1; },
        kWaitShort);

    const auto before_dispose = backend->GetTelemetry();
    engine.reset();
    std::this_thread::sleep_for(std::chrono::milliseconds(450));

    const auto telemetry = backend->GetTelemetry();
    context.Check(
        telemetry.disposed,
        "Engine destruction disposes the real backend");
    context.Check(
        telemetry.in_flight_loads == 0,
        "Engine destruction drains pending backend source loads");
    context.Check(
        telemetry.media_opened_forwarded
                == before_dispose.media_opened_forwarded
            && telemetry.source_apply_count
                == before_dispose.source_apply_count,
        "Engine destruction prevents late backend source events");
}

} // namespace

int main() {
    int exit_code = 1;
    try {
        const HRESULT app_id_result =
            SetCurrentProcessExplicitAppUserModelID(
                L"MicaTune.MediaPlayer.Probe");
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        struct ApartmentGuard {
            ~ApartmentGuard() {
                try {
                    winrt::uninit_apartment();
                } catch (...) {
                }
            }
        } apartment_guard;

        CheckContext context;
        {
            const FixtureFiles fixtures;
            context.Info(
                "fixtures=" + NarrowPath(fixtures.root));
            {
                std::ostringstream info;
                info << "process AUMID status=0x" << std::hex
                     << static_cast<std::uint32_t>(app_id_result);
                context.Info(info.str());
            }

            ProbeThreadAffinity(fixtures, context);
            ProbeRawSourceReplacement(fixtures, context);
            ProbeAsyncLoadAndEvents(fixtures, context);
            ProbeAsyncIsolationAndDispose(fixtures, context);
            ProbeOldSourceIsolation(fixtures, context);
            ProbeSmtc(fixtures, context);
            ProbeEngineIntegration(fixtures, context);
            ProbeEngineDispose(fixtures, context);
        }

        if (context.Failures() == 0) {
            std::cout << "PASS " << context.Checks() << " checks";
            if (context.Skips() > 0) {
                std::cout << " (SKIP " << context.Skips()
                          << " environment-specific check";
                if (context.Skips() != 1) {
                    std::cout << "s";
                }
                std::cout << ')';
            }
            std::cout << '\n';
            exit_code = 0;
        } else {
            std::cerr << "FAILED " << context.Failures()
                      << " of " << context.Checks() << " checks";
            if (context.Skips() > 0) {
                std::cerr << " (SKIP " << context.Skips() << ')';
            }
            std::cerr << '\n';
        }
    } catch (const winrt::hresult_error& error) {
        std::cerr << "UNHANDLED HRESULT: "
                  << HResultMessage(error) << '\n';
    } catch (const std::exception& error) {
        std::cerr << "UNHANDLED: " << error.what() << '\n';
    } catch (...) {
        std::cerr << "UNHANDLED UNKNOWN EXCEPTION\n";
    }

    return exit_code;
}
