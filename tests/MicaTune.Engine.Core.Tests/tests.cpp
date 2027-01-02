// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "FakePlaybackBackend.h"
#include "ManualPlaybackExecutor.h"
#include "SequenceRandom.h"

#include "micatune/playback/engine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <future>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace Playback = micatune::playback;
using namespace MicaTune::Engine::Core::Tests;
using Playback::TrackData;

namespace {

int _checks = 0;
int _failures = 0;

void Check(bool condition, const char* expression, int line) {
    ++_checks;
    if (condition) {
        return;
    }

    ++_failures;
    std::cerr << "FAIL line " << line << ": " << expression << '\n';
}

#define CHECK(condition, description) \
    Check((condition), (description), __LINE__)

Playback::PlaybackDuration Seconds(std::int64_t value) {
    return std::chrono::duration_cast<Playback::PlaybackDuration>(
        std::chrono::seconds(value));
}

Playback::PlaybackDuration Milliseconds(std::int64_t value) {
    return std::chrono::duration_cast<Playback::PlaybackDuration>(
        std::chrono::milliseconds(value));
}

std::uint64_t TestId(std::string_view value) {
    if (value.size() == 1 && value[0] >= 'A' && value[0] <= 'Z') {
        return static_cast<std::uint64_t>(value[0] - 'A' + 1);
    }

    return 0;
}

TrackData Track(const std::string& label) {
    const auto id = TestId(label);
    const auto file_name = label + ".wav";
    const auto file_path = "C:\\Music\\" + file_name;
    return TrackData{
        Playback::TrackId{id},
        Playback::RootId{0},
        Playback::RelativePath{file_name},
        Playback::FilePath{file_path},
        "Track " + label,
        file_name,
        ".WAV"};
}

struct EventLog {
    std::vector<Playback::PlaybackEvent> Events;

    template <typename Event>
    std::size_t Count() const {
        return static_cast<std::size_t>(std::count_if(
            Events.begin(),
            Events.end(),
            [](const Playback::PlaybackEvent& event) {
                return std::holds_alternative<Event>(event);
            }));
    }
};

struct Fixture {
    std::shared_ptr<EventLog> Events = std::make_shared<EventLog>();
    std::shared_ptr<ManualPlaybackExecutor> Executor =
        std::make_shared<ManualPlaybackExecutor>();
    std::shared_ptr<FakePlaybackBackend> BackendOwner;
    FakePlaybackBackend* Backend = nullptr;
    std::unique_ptr<Playback::PlaybackEngine> Engine;
};

Fixture CreateFixture(
    std::unique_ptr<FakePlaybackBackend> backend,
    Playback::RepeatMode repeat_mode = Playback::RepeatMode::All,
    bool shuffle = false,
    std::shared_ptr<Playback::IRandomSource> random_source = {},
    double volume = 0.8,
    bool is_muted = false) {
    Fixture fixture;
    std::shared_ptr<FakePlaybackBackend> backend_owner(std::move(backend));
    fixture.BackendOwner = backend_owner;
    fixture.Backend = backend_owner.get();
    const auto events = fixture.Events;
    Playback::PlaybackOptions options;
    options.volume = volume;
    options.is_muted = is_muted;
    options.shuffle = shuffle;
    options.repeat_mode = repeat_mode;
    options.random_source = std::move(random_source);
    options.event_callback =
        [events](const Playback::PlaybackEvent& event) {
            events->Events.push_back(event);
        };
    fixture.Engine = std::make_unique<Playback::PlaybackEngine>(
        std::move(backend_owner),
        std::move(options),
        fixture.Executor);
    return fixture;
}

Fixture CreateFixture(
    Playback::RepeatMode repeat_mode = Playback::RepeatMode::All,
    bool shuffle = false,
    std::shared_ptr<Playback::IRandomSource> random_source = {},
    double volume = 0.8,
    bool is_muted = false) {
    return CreateFixture(
        std::make_unique<FakePlaybackBackend>(),
        repeat_mode,
        shuffle,
        std::move(random_source),
        volume,
        is_muted);
}

template <typename Result>
Result Run(Fixture& fixture, std::future<Result> future) {
    fixture.Executor->RunAll();
    return future.get();
}

void Run(Fixture& fixture, std::future<void> future) {
    fixture.Executor->RunAll();
    future.get();
}

void Pump(Fixture& fixture) {
    fixture.Executor->RunAll();
}

Playback::PlaybackSelectionResult SelectAndOpen(
    Fixture& fixture,
    const TrackData& track,
    bool autoplay = false,
    Playback::PlaybackDuration start_at = Playback::zero_duration) {
    const auto result = Run(
        fixture,
        fixture.Engine->SelectTrack(track, autoplay, start_at));
    if (result == Playback::PlaybackSelectionResult::LoadStarted) {
        fixture.Backend->RaiseMediaOpened();
        Pump(fixture);
    }

    return result;
}

std::optional<Playback::TrackId> CurrentId(const Fixture& fixture) {
    const auto snapshot = fixture.Engine->Snapshot();
    std::optional<Playback::TrackId> current;
    if (snapshot->current_track.has_value()) {
        current = snapshot->current_track->id;
    }
    return current;
}

bool IsPlaying(const Fixture& fixture) {
    return fixture.Engine->Snapshot()->is_playing;
}

bool IsBusy(const Fixture& fixture) {
    return fixture.Engine->Snapshot()->is_busy;
}

void TestQueueAndEmptyOperations() {
    Fixture fixture = CreateFixture(
        Playback::RepeatMode::One,
        true,
        {},
        2.0,
        true);
    auto& backend = *fixture.Backend;
    auto& engine = *fixture.Engine;

    CHECK(std::abs(engine.Snapshot()->volume - 1.0) < 0.000001,
        "constructor clamps volume");
    CHECK(std::abs(backend.Volume - 1.0) < 0.000001,
        "constructor applies volume to backend");
    CHECK(engine.Snapshot()->is_muted && backend.IsMuted,
        "constructor applies mute state");
    CHECK(engine.Snapshot()->shuffle, "constructor applies shuffle state");
    CHECK(engine.Snapshot()->repeat_mode == Playback::RepeatMode::One,
        "constructor applies repeat mode");
    CHECK(!engine.Snapshot()->TrackCount(),
        "new engine has empty queue");
    CHECK(std::abs(engine.Snapshot()->progress_value) < 0.000001,
        "empty engine has zero progress");

    const auto first = Track("A");
    const auto second = Track("B");
    const auto third = Track("C");
    Run(fixture, engine.SetQueue({first, second, third}));
    CHECK(engine.Snapshot()->TrackCount() == 3,
        "queue count is updated");
    CHECK((*engine.Snapshot()->tracks
            == std::vector<TrackData>{first, second, third}),
        "queue order is preserved");

    const auto not_in_queue = Run(
        fixture,
        engine.SelectTrack(Track("Z"), true));
    CHECK(not_in_queue == Playback::PlaybackSelectionResult::NotInQueue,
        "unknown track is rejected");
    CHECK(backend.SetSourceCalls.empty(),
        "unknown track does not touch backend");
    CHECK(!engine.Snapshot()->current_track.has_value(),
        "unknown track does not become current");

    const auto next_selected = Run(fixture, engine.Next());
    CHECK(next_selected, "next without current selects first track");
    CHECK(CurrentId(fixture) == first.id,
        "next without current uses queue head");
    CHECK(backend.SetSourceCalls
            == std::vector<Playback::FilePath>{first.file_path},
        "next loads first source");

    Run(fixture, engine.ClearQueue());
    CHECK(engine.Snapshot()->TrackCount() == 0,
        "clear queue empties tracks");
    CHECK(!engine.Snapshot()->current_track.has_value(),
        "clear queue clears current track");
    CHECK(backend.ClearSourceCalls == 1,
        "clear queue clears backend source");
    CHECK(!backend.TransportStatusUpdates.empty()
            && !backend.TransportStatusUpdates.back(),
        "clear queue updates transport");

    Run(fixture, engine.TogglePlayPause());
    Run(fixture, engine.PlayAll());
    CHECK(!Run(fixture, engine.Next()), "empty queue next returns false");
    CHECK(backend.SetSourceCalls.size() == 1,
        "empty queue operations do not load sources");
}

void TestSelectionOpenReopenAndPendingSeek() {
    auto backend = std::make_unique<FakePlaybackBackend>();
    backend->Duration = Seconds(120);
    Fixture fixture = CreateFixture(std::move(backend));
    auto& raw_backend = *fixture.Backend;
    auto& engine = *fixture.Engine;
    const auto first = Track("A");
    const auto second = Track("B");
    Run(fixture, engine.SetQueue({first, second}));

    Run(fixture, engine.PlayAll());
    CHECK(IsBusy(fixture), "play all starts asynchronous load");
    CHECK(CurrentId(fixture) == first.id,
        "play all selects queue head");
    CHECK(raw_backend.SetSourceCalls
            == std::vector<Playback::FilePath>{first.file_path},
        "play all loads first path");
    CHECK(raw_backend.PauseCalls == 1,
        "new selection pauses backend");
    CHECK(raw_backend.PlayCalls == 0,
        "play all does not play before media opens");
    CHECK(fixture.Events->Count<Playback::TrackOpenedEvent>() == 0,
        "media open event is required before playback");
    CHECK(fixture.Events->Count<Playback::StateChangedEvent>() > 0,
        "selection raises state changes");

    raw_backend.RaiseMediaOpened();
    Pump(fixture);
    CHECK(!IsBusy(fixture), "media opened clears busy state");
    CHECK(engine.Snapshot()->duration == Seconds(120),
        "media opened captures duration");
    CHECK(engine.Snapshot()->position == Playback::zero_duration,
        "new track starts at zero");
    CHECK(raw_backend.MetadataUpdates
            == std::vector<TrackData>{first},
        "media opened updates metadata");
    CHECK(fixture.Events->Count<Playback::TrackOpenedEvent>() == 1,
        "track opened event fires once");
    CHECK(raw_backend.PlayCalls == 1,
        "pending autoplay starts backend");
    CHECK(IsPlaying(fixture),
        "engine reports playing after backend state event");
    CHECK(fixture.Events->Count<Playback::PlayingChangedEvent>() == 1,
        "playing event fires on start");
    CHECK(!raw_backend.TransportStatusUpdates.empty()
            && raw_backend.TransportStatusUpdates.back(),
        "transport status reports playing");

    const auto source_calls = raw_backend.SetSourceCalls.size();
    const auto save_count =
        fixture.Events->Count<Playback::StateSaveRequestedEvent>();
    const auto reopened = Run(
        fixture,
        engine.SelectTrack(first, false, Seconds(25)));
    CHECK(reopened == Playback::PlaybackSelectionResult::ReopenedSameTrack,
        "same source is reopened");
    CHECK(raw_backend.SetSourceCalls.size() == source_calls,
        "reopen does not reload source");
    CHECK(engine.Snapshot()->position == Seconds(25),
        "reopen seeks to requested position");
    CHECK(raw_backend.PositionRequests.back() == Seconds(25),
        "reopen forwards seek to backend");
    CHECK(fixture.Events->Count<Playback::StateSaveRequestedEvent>()
            == save_count + 1,
        "reopen requests state save");

    const auto clamped = Run(
        fixture,
        engine.SelectTrack(first, false, Seconds(300)));
    CHECK(clamped == Playback::PlaybackSelectionResult::ReopenedSameTrack,
        "clamped reopen reuses source");
    CHECK(engine.Snapshot()->position == Seconds(120),
        "reopen clamps position to duration");
    CHECK(raw_backend.PositionRequests.back() == Seconds(120),
        "clamped reopen forwards clamp to backend");

    const auto select_second = Run(
        fixture,
        engine.SelectTrack(second, false, Seconds(300)));
    CHECK(select_second == Playback::PlaybackSelectionResult::LoadStarted,
        "second track starts loading");
    CHECK(CurrentId(fixture) == second.id,
        "second track becomes current");
    CHECK(IsBusy(fixture), "second track is busy before open");
    CHECK(engine.Snapshot()->position == Playback::zero_duration
            && engine.Snapshot()->duration == Playback::zero_duration,
        "new load resets timing");
    CHECK(raw_backend.SetSourceCalls.back() == second.file_path,
        "second track path is loaded");
    CHECK(raw_backend.PlayCalls == 1,
        "paused selection does not autoplay");

    raw_backend.RaiseMediaOpened();
    Pump(fixture);
    const auto end_clamp = Seconds(120) - Milliseconds(50);
    CHECK(!IsBusy(fixture), "second track open clears busy state");
    CHECK(engine.Snapshot()->position == end_clamp,
        "pending seek falls back before media end");
    CHECK(raw_backend.PositionRequests.back() == end_clamp,
        "pending end clamp reaches backend");
    CHECK(raw_backend.PlayCalls == 1,
        "paused selection stays paused after open");
    CHECK(raw_backend.MetadataUpdates.back() == second,
        "second metadata update uses second track");
}

void TestLoadingRaceAndFailures() {
    auto race_backend = std::make_unique<FakePlaybackBackend>();
    race_backend->HoldSetSource = true;
    race_backend->Duration = Seconds(10);
    Fixture race = CreateFixture(std::move(race_backend));
    const auto first = Track("A");
    const auto second = Track("B");
    Run(race, race.Engine->SetQueue({first, second}));

    auto load_first =
        race.Engine->SelectTrack(first, true);
    auto load_second =
        race.Engine->SelectTrack(second, true);
    race.Executor->RunAll();
    CHECK(load_first.get() == Playback::PlaybackSelectionResult::LoadStarted,
        "first source load starts");
    CHECK(load_second.get() == Playback::PlaybackSelectionResult::LoadStarted,
        "second source load starts");
    CHECK(race.Backend->PendingSourceCount() == 2,
        "both source loads are held");
    CHECK(CurrentId(race) == second.id,
        "latest selection becomes current");
    CHECK(race.Backend->SetSourceVersions[0]
            != race.Backend->SetSourceVersions[1],
        "each source load receives a distinct version");

    race.Backend->CompletePendingSource(0);
    Pump(race);
    race.Backend->RaiseMediaOpened();
    Pump(race);
    CHECK(IsBusy(race), "stale media open is ignored");
    CHECK(race.Backend->MetadataUpdates.empty(),
        "stale media open does not update metadata");

    race.Backend->CompletePendingSource(1);
    Pump(race);
    CHECK(IsBusy(race), "latest load remains busy until open");
    race.Backend->RaiseMediaOpened();
    Pump(race);
    CHECK(!IsBusy(race), "latest media open completes load");
    CHECK(CurrentId(race) == second.id,
        "latest selection remains current");
    CHECK(race.Backend->MetadataUpdates
            == std::vector<TrackData>{second},
        "latest metadata is applied");
    CHECK(race.Backend->PlayCalls == 1,
        "latest autoplay starts once");

    auto out_of_order_backend = std::make_unique<FakePlaybackBackend>();
    out_of_order_backend->HoldSetSource = true;
    out_of_order_backend->Duration = Seconds(10);
    Fixture out_of_order = CreateFixture(std::move(out_of_order_backend));
    Run(out_of_order, out_of_order.Engine->SetQueue({first, second}));
    auto first_load =
        out_of_order.Engine->SelectTrack(first, true);
    auto second_load =
        out_of_order.Engine->SelectTrack(second, true);
    out_of_order.Executor->RunAll();
    first_load.get();
    second_load.get();
    const auto first_version =
        out_of_order.Backend->SetSourceVersions[0];

    out_of_order.Backend->CompletePendingSource(1);
    Pump(out_of_order);
    CHECK(out_of_order.Backend->CurrentSourcePath == second.file_path
            && out_of_order.Backend->ActiveSourceVersion
                == out_of_order.Backend->SetSourceVersions[1],
        "newer source becomes backend active source");
    out_of_order.Backend->CompletePendingSource(0);
    Pump(out_of_order);
    CHECK(out_of_order.Backend->CurrentSourcePath == second.file_path
            && out_of_order.Backend->ActiveSourceVersion
                == out_of_order.Backend->SetSourceVersions[1],
        "stale completion does not overwrite newer backend source");
    out_of_order.Backend->RaiseMediaOpenedForVersion(first_version);
    Pump(out_of_order);
    CHECK(IsBusy(out_of_order),
        "late media-open event from older source is ignored");
    CHECK(out_of_order.Backend->MetadataUpdates.empty(),
        "late older media-open event does not update metadata");
    out_of_order.Backend->RaiseMediaOpened();
    Pump(out_of_order);
    CHECK(!IsBusy(out_of_order), "newer tagged media-open completes load");
    CHECK(CurrentId(out_of_order) == second.id,
        "newer tagged media-open keeps latest track current");
    CHECK(out_of_order.Backend->MetadataUpdates
            == std::vector<TrackData>{second},
        "newer tagged media-open applies latest metadata");
    CHECK(out_of_order.Backend->PlayCalls == 1,
        "newer tagged media-open autoplays once");

    auto failing_backend = std::make_unique<FakePlaybackBackend>();
    failing_backend->Duration = Seconds(10);
    failing_backend->LoadFailure = "source not found";
    Fixture failing = CreateFixture(std::move(failing_backend));
    Run(failing, failing.Engine->SetQueue({first}));
    const auto failed_result = Run(
        failing,
        failing.Engine->SelectTrack(first, true, Seconds(3)));
    CHECK(failed_result == Playback::PlaybackSelectionResult::LoadFailed,
        "source failure reports load failed");
    CHECK(!IsBusy(failing), "load failure clears busy state");
    const auto open_failed = std::find_if(
        failing.Events->Events.begin(),
        failing.Events->Events.end(),
        [](const Playback::PlaybackEvent& event) {
            return std::holds_alternative<Playback::OpenFailedEvent>(event);
        });
    CHECK(open_failed != failing.Events->Events.end(),
        "load failure emits open failed event");
    if (open_failed != failing.Events->Events.end()) {
        const auto& event =
            std::get<Playback::OpenFailedEvent>(*open_failed);
        CHECK(event.track == first, "load failure reports track");
        CHECK(event.message == "source not found",
            "load failure reports backend message");
    }
    CHECK(failing.Events->Count<Playback::StateChangedEvent>() > 0,
        "load failure raises state change");
    CHECK(failing.Backend->SetSourceCalls.size() == 1,
        "load failure calls backend once");

    failing.Backend->LoadFailure.reset();
    Run(failing, failing.Engine->TogglePlayPause());
    CHECK(failing.Backend->SetSourceCalls.size() == 2,
        "toggle after load failure reloads current source");
    CHECK(IsBusy(failing),
        "toggle after load failure marks retry as busy");
    CHECK(CurrentId(failing) == first.id,
        "toggle after load failure keeps current track");
    CHECK(failing.Backend->PlayCalls == 0,
        "retry waits for media open before autoplay");
    failing.Backend->RaiseMediaOpened();
    Pump(failing);
    CHECK(failing.Engine->Snapshot()->position == Seconds(3),
        "retry preserves pending start position");
    CHECK(failing.Backend->PlayCalls == 1,
        "retry autoplays after media open");
    CHECK(IsPlaying(failing),
        "retry reports playing after media open");

    Fixture pre_open = CreateFixture();
    pre_open.Backend->Duration = Seconds(10);
    Run(pre_open, pre_open.Engine->SetQueue({first}));
    CHECK(Run(pre_open, pre_open.Engine->SelectTrack(first, true))
            == Playback::PlaybackSelectionResult::LoadStarted,
        "pre-open failure fixture starts loading");
    CHECK(IsBusy(pre_open), "pre-open failure fixture is busy");
    pre_open.Backend->RaiseMediaFailed("open failed");
    Pump(pre_open);
    CHECK(!IsBusy(pre_open), "pre-open media failure clears busy state");
    Run(pre_open, pre_open.Engine->TogglePlayPause());
    CHECK(pre_open.Backend->SetSourceCalls.size() == 2,
        "toggle after pre-open media failure reloads current source");
    CHECK(IsBusy(pre_open), "pre-open failure retry becomes busy");
    CHECK(pre_open.Backend->PlayCalls == 0,
        "pre-open failure retry waits for media open");
    pre_open.Backend->RaiseMediaOpened();
    Pump(pre_open);
    CHECK(pre_open.Backend->PlayCalls == 1 && IsPlaying(pre_open),
        "pre-open failure retry autoplays after media open");

    auto stale_failure_backend = std::make_unique<FakePlaybackBackend>();
    stale_failure_backend->HoldSetSource = true;
    Fixture stale_failure =
        CreateFixture(std::move(stale_failure_backend));
    Run(stale_failure, stale_failure.Engine->SetQueue({first, second}));
    auto stale_load =
        stale_failure.Engine->SelectTrack(first, true);
    auto winner_load =
        stale_failure.Engine->SelectTrack(second, true);
    stale_failure.Executor->RunAll();
    stale_load.get();
    winner_load.get();
    stale_failure.Backend->CompletePendingSource(
        0,
        std::string("stale failure"));
    Pump(stale_failure);
    CHECK(stale_failure.Events->Count<Playback::OpenFailedEvent>() == 0,
        "stale source failure does not report open failure");
    stale_failure.Backend->CompletePendingSource(1);
    stale_failure.Backend->RaiseMediaOpened();
    Pump(stale_failure);
    CHECK(!IsBusy(stale_failure),
        "winner loads after stale failure");

    auto dispose_backend = std::make_unique<FakePlaybackBackend>();
    dispose_backend->HoldSetSource = true;
    Fixture disposed = CreateFixture(std::move(dispose_backend));
    Run(disposed, disposed.Engine->SetQueue({first}));
    Run(disposed, disposed.Engine->SelectTrack(first, true));
    disposed.Engine.reset();
    CHECK(disposed.Backend->DisposeCalls == 1,
        "engine destruction releases backend once");
    disposed.Backend->CompletePendingSource(0);
    Pump(disposed);
    CHECK(!disposed.Backend->CurrentSourcePath.has_value(),
        "disposed engine prevents stale source completion");
    CHECK(disposed.Backend->SetSourceCalls.size() == 1,
        "disposed engine does not touch backend after destruction");

    auto clear_backend = std::make_unique<FakePlaybackBackend>();
    clear_backend->HoldSetSource = true;
    Fixture clear = CreateFixture(std::move(clear_backend));
    Run(clear, clear.Engine->SetQueue({first}));
    Run(clear, clear.Engine->SelectTrack(first, true));
    Run(clear, clear.Engine->ClearQueue());
    clear.Backend->CompletePendingSource(0);
    Pump(clear);
    clear.Backend->RaiseMediaOpened();
    Pump(clear);
    CHECK(!clear.Backend->CurrentSourcePath.has_value(),
        "clearing queue prevents stale source completion");
    CHECK(!IsBusy(clear), "clearing queue supersedes pending source load");
}

void TestTogglePlayPauseAndEndReset() {
    auto backend = std::make_unique<FakePlaybackBackend>();
    backend->Duration = Seconds(100);
    Fixture fixture = CreateFixture(std::move(backend));
    auto& raw_backend = *fixture.Backend;
    auto& engine = *fixture.Engine;
    Run(fixture, engine.SetQueue({Track("A"), Track("B")}));

    Run(fixture, engine.TogglePlayPause());
    CHECK(IsBusy(fixture), "toggle without current selects first track");
    CHECK(raw_backend.SetSourceCalls.size() == 1,
        "toggle loads first source");
    CHECK(raw_backend.PlayCalls == 0,
        "toggle waits for media open");
    Run(fixture, engine.TogglePlayPause());
    CHECK(raw_backend.SetSourceCalls.size() == 1,
        "toggle before open does not reload source");
    CHECK(raw_backend.PlayCalls == 0,
        "toggle before open only marks pending autoplay");
    raw_backend.RaiseMediaOpened();
    Pump(fixture);
    CHECK(raw_backend.PlayCalls == 1,
        "pending autoplay starts after open");
    CHECK(IsPlaying(fixture),
        "engine is playing after open");
    CHECK(fixture.Events->Count<Playback::PlayingChangedEvent>() == 1,
        "playing event fires on start");

    const auto pauses = raw_backend.PauseCalls;
    Run(fixture, engine.TogglePlayPause());
    CHECK(raw_backend.PauseCalls == pauses + 1,
        "toggle playing track pauses backend");
    CHECK(!IsPlaying(fixture), "pause state reaches engine");
    CHECK(fixture.Events->Count<Playback::PlayingChangedEvent>() == 2,
        "playing event fires on pause");
    CHECK(!raw_backend.TransportStatusUpdates.empty()
            && !raw_backend.TransportStatusUpdates.back(),
        "pause updates transport status");

    raw_backend.RaisePosition(Milliseconds(99'950));
    Pump(fixture);
    const auto plays = raw_backend.PlayCalls;
    Run(fixture, engine.TogglePlayPause());
    CHECK(raw_backend.PositionRequests.back() == Playback::zero_duration,
        "near-end play resets position");
    CHECK(engine.Snapshot()->position == Playback::zero_duration,
        "near-end play updates engine position");
    CHECK(raw_backend.PlayCalls == plays + 1,
        "near-end play resumes backend");
    CHECK(IsPlaying(fixture), "near-end play reports playing");
}

void TestLinearNavigationAndPreviousThreshold() {
    auto backend = std::make_unique<FakePlaybackBackend>();
    backend->Duration = Seconds(10);
    Fixture fixture = CreateFixture(
        std::move(backend),
        Playback::RepeatMode::Off,
        false,
        {},
        0.8,
        false);
    const auto first = Track("A");
    const auto second = Track("B");
    const auto third = Track("C");
    Run(fixture, fixture.Engine->SetQueue({first, second, third}));

    SelectAndOpen(fixture, first);
    CHECK(CurrentId(fixture) == first.id && !IsPlaying(fixture),
        "paused initial selection");
    CHECK(Run(fixture, fixture.Engine->Next()),
        "next moves to second track");
    CHECK(CurrentId(fixture) == second.id, "second track selected");
    CHECK(fixture.Backend->SetSourceCalls.back() == second.file_path,
        "second source requested");
    fixture.Backend->RaiseMediaOpened();
    Pump(fixture);
    CHECK(IsPlaying(fixture), "next autoplays second track");
    CHECK(Run(fixture, fixture.Engine->Next()),
        "next moves to third track");
    CHECK(CurrentId(fixture) == third.id, "third track selected");
    fixture.Backend->RaiseMediaOpened();
    Pump(fixture);

    const auto source_calls = fixture.Backend->SetSourceCalls.size();
    CHECK(!Run(fixture, fixture.Engine->Next()),
        "next at end stops in repeat off");
    CHECK(CurrentId(fixture) == third.id,
        "end navigation keeps current track");
    CHECK(fixture.Backend->SetSourceCalls.size() == source_calls,
        "end navigation does not load source");

    Run(fixture, fixture.Engine->Previous());
    CHECK(CurrentId(fixture) == second.id,
        "previous moves to second track");
    CHECK(fixture.Backend->SetSourceCalls.back() == second.file_path,
        "previous requests second source");
    fixture.Backend->RaiseMediaOpened();
    Pump(fixture);

    fixture.Backend->RaisePosition(Seconds(3) + Milliseconds(500));
    Pump(fixture);
    const auto saves =
        fixture.Events->Count<Playback::StateSaveRequestedEvent>();
    const auto state_changes =
        fixture.Events->Count<Playback::StateChangedEvent>();
    const auto calls_before_rewind =
        fixture.Backend->SetSourceCalls.size();
    Run(fixture, fixture.Engine->Previous());
    CHECK(CurrentId(fixture) == second.id,
        "previous after three seconds stays on track");
    CHECK(fixture.Engine->Snapshot()->position == Playback::zero_duration,
        "previous after three seconds rewinds");
    CHECK(fixture.Backend->PositionRequests.back()
            == Playback::zero_duration,
        "rewind forwards zero position");
    CHECK(fixture.Backend->SetSourceCalls.size()
            == calls_before_rewind,
        "rewind does not reload source");
    CHECK(fixture.Events->Count<Playback::StateSaveRequestedEvent>()
            == saves + 1,
        "rewind requests state save");
    CHECK(fixture.Events->Count<Playback::StateChangedEvent>()
            > state_changes,
        "rewind raises state change");

    Run(fixture, fixture.Engine->Previous());
    CHECK(CurrentId(fixture) == first.id,
        "previous at start moves to first track");
    fixture.Backend->RaiseMediaOpened();
    Pump(fixture);
    const auto calls_at_start =
        fixture.Backend->SetSourceCalls.size();
    const auto saves_at_start =
        fixture.Events->Count<Playback::StateSaveRequestedEvent>();
    Run(fixture, fixture.Engine->Previous());
    CHECK(CurrentId(fixture) == first.id,
        "previous at queue start stays on first track");
    CHECK(fixture.Engine->Snapshot()->position == Playback::zero_duration,
        "previous at queue start stays at zero");
    CHECK(fixture.Backend->SetSourceCalls.size() == calls_at_start,
        "previous at queue start does not reload");
    CHECK(fixture.Events->Count<Playback::StateSaveRequestedEvent>()
            == saves_at_start,
        "previous at queue start does not request save");
}

void TestRepeatModesAndWrap() {
    auto backend = std::make_unique<FakePlaybackBackend>();
    backend->Duration = Seconds(10);
    Fixture fixture = CreateFixture(std::move(backend));
    const auto first = Track("A");
    const auto second = Track("B");
    const auto third = Track("C");
    Run(fixture, fixture.Engine->SetQueue({first, second, third}));

    SelectAndOpen(fixture, third, true);
    CHECK(Run(fixture, fixture.Engine->Next()),
        "repeat all wraps at end");
    CHECK(CurrentId(fixture) == first.id,
        "repeat all wraps to first track");
    fixture.Backend->RaiseMediaOpened();
    Pump(fixture);
    Run(fixture, fixture.Engine->CycleRepeatMode());
    CHECK(fixture.Engine->Snapshot()->repeat_mode
            == Playback::RepeatMode::One,
        "repeat cycle all to one");
    CHECK(Run(fixture, fixture.Engine->Next()),
        "manual next still advances in repeat one");
    CHECK(CurrentId(fixture) == second.id,
        "repeat one manual next selects second");
    fixture.Backend->RaiseMediaOpened();
    Pump(fixture);
    Run(fixture, fixture.Engine->CycleRepeatMode());
    CHECK(fixture.Engine->Snapshot()->repeat_mode
            == Playback::RepeatMode::Off,
        "repeat cycle one to off");
    SelectAndOpen(fixture, third, true);
    const auto source_calls = fixture.Backend->SetSourceCalls.size();
    CHECK(!Run(fixture, fixture.Engine->Next()),
        "repeat off stops at queue end");
    CHECK(CurrentId(fixture) == third.id,
        "repeat off keeps final track");
    CHECK(fixture.Backend->SetSourceCalls.size() == source_calls,
        "repeat off end does not reload");
    Run(fixture, fixture.Engine->CycleRepeatMode());
    CHECK(fixture.Engine->Snapshot()->repeat_mode
            == Playback::RepeatMode::All,
        "repeat cycle off to all");
    CHECK(Run(fixture, fixture.Engine->Next()),
        "repeat all resumes wrapping");
    CHECK(CurrentId(fixture) == first.id,
        "repeat all returns to queue head");
}

void TestShuffleHistoryAndReset() {
    auto random = std::make_shared<SequenceRandom>();
    random->Enqueue({2, 0, 0, 0, 0});
    auto backend = std::make_unique<FakePlaybackBackend>();
    backend->Duration = Seconds(10);
    Fixture fixture = CreateFixture(
        std::move(backend),
        Playback::RepeatMode::Off,
        true,
        random,
        0.8,
        false);
    const auto first = Track("A");
    const auto second = Track("B");
    const auto third = Track("C");
    const auto fourth = Track("D");
    Run(fixture, fixture.Engine->SetQueue({first, second, third, fourth}));

    SelectAndOpen(fixture, first);
    CHECK(Run(fixture, fixture.Engine->Next()),
        "shuffle first next succeeds");
    CHECK(CurrentId(fixture) == fourth.id,
        "shuffle obeys deterministic first candidate");
    fixture.Backend->RaiseMediaOpened();
    Pump(fixture);
    CHECK(Run(fixture, fixture.Engine->Next()),
        "shuffle second next succeeds");
    CHECK(CurrentId(fixture) == second.id,
        "shuffle excludes visited tracks");
    fixture.Backend->RaiseMediaOpened();
    Pump(fixture);
    CHECK(Run(fixture, fixture.Engine->Next()),
        "shuffle third next succeeds");
    CHECK(CurrentId(fixture) == third.id,
        "shuffle reaches final remaining candidate");
    fixture.Backend->RaiseMediaOpened();
    Pump(fixture);

    const auto source_calls = fixture.Backend->SetSourceCalls.size();
    CHECK(!Run(fixture, fixture.Engine->Next()),
        "shuffle repeat off stops when history is exhausted");
    CHECK(CurrentId(fixture) == third.id,
        "exhausted shuffle keeps current track");
    CHECK(fixture.Backend->SetSourceCalls.size() == source_calls,
        "exhausted shuffle does not reload");
    Run(fixture, fixture.Engine->Previous());
    CHECK(CurrentId(fixture) == second.id,
        "previous ignores shuffle order");
    fixture.Backend->RaiseMediaOpened();
    Pump(fixture);
    CHECK(Run(fixture, fixture.Engine->Next()),
        "shuffle can revisit previous track");
    CHECK(CurrentId(fixture) == third.id,
        "removed history entry becomes candidate");
    fixture.Backend->RaiseMediaOpened();
    Pump(fixture);
    Run(fixture, fixture.Engine->CycleRepeatMode());
    CHECK(fixture.Engine->Snapshot()->repeat_mode
            == Playback::RepeatMode::All,
        "shuffle repeat mode switched to all");
    CHECK(Run(fixture, fixture.Engine->Next()),
        "shuffle repeat all resets history");
    CHECK(CurrentId(fixture) == first.id,
        "shuffle reset chooses deterministic candidate");
    CHECK(random->RemainingCount() == 0,
        "all deterministic random values were consumed");
    Run(fixture, fixture.Engine->ToggleShuffle());
    CHECK(!fixture.Engine->Snapshot()->shuffle,
        "shuffle toggles off");
    Run(fixture, fixture.Engine->ToggleShuffle());
    CHECK(fixture.Engine->Snapshot()->shuffle,
        "shuffle toggles back on");
}

void TestMediaEndedBehavior() {
    {
        auto backend = std::make_unique<FakePlaybackBackend>();
        backend->Duration = Seconds(10);
        Fixture fixture = CreateFixture(
            std::move(backend),
            Playback::RepeatMode::One,
            false,
            {},
            0.8,
            false);
        const auto first = Track("A");
        Run(fixture, fixture.Engine->SetQueue({first, Track("B")}));
        SelectAndOpen(fixture, first, true);
        fixture.Backend->RaisePosition(Seconds(9));
        Pump(fixture);
        fixture.Backend->RaiseMediaEnded();
        Pump(fixture);
        CHECK(CurrentId(fixture) == first.id,
            "repeat one keeps current track");
        CHECK(fixture.Engine->Snapshot()->position
                == Playback::zero_duration,
            "repeat one rewinds position");
        CHECK(fixture.Backend->PlayCalls == 2,
            "repeat one replays backend");
    }

    {
        auto backend = std::make_unique<FakePlaybackBackend>();
        backend->Duration = Seconds(10);
        Fixture fixture = CreateFixture(std::move(backend));
        const auto first = Track("A");
        const auto second = Track("B");
        const auto third = Track("C");
        Run(fixture, fixture.Engine->SetQueue({first, second, third}));
        SelectAndOpen(fixture, third, true);
        fixture.Backend->RaiseMediaEnded();
        Pump(fixture);
        CHECK(CurrentId(fixture) == first.id,
            "repeat all advances from end to head");
        CHECK(fixture.Backend->SetSourceCalls.size() == 2,
            "repeat all loads next source");
        CHECK(IsBusy(fixture),
            "repeat all waits for next media open");
        fixture.Backend->RaiseMediaOpened();
        Pump(fixture);
        CHECK(fixture.Backend->PlayCalls == 2,
            "repeat all autoplays next track");
        CHECK(IsPlaying(fixture),
            "repeat all reports playing after open");
    }

    {
        auto backend = std::make_unique<FakePlaybackBackend>();
        backend->Duration = Seconds(10);
        Fixture fixture = CreateFixture(
            std::move(backend),
            Playback::RepeatMode::Off,
            false,
            {},
            0.8,
            false);
        const auto first = Track("A");
        const auto second = Track("B");
        Run(fixture, fixture.Engine->SetQueue({first, second}));
        SelectAndOpen(fixture, second, true);
        const auto saves =
            fixture.Events->Count<Playback::StateSaveRequestedEvent>();
        const auto changes =
            fixture.Events->Count<Playback::StateChangedEvent>();
        fixture.Backend->RaisePosition(Seconds(9));
        Pump(fixture);
        fixture.Backend->RaiseMediaEnded();
        Pump(fixture);
        CHECK(CurrentId(fixture) == second.id,
            "repeat off keeps final track");
        CHECK(fixture.Engine->Snapshot()->position
                == Playback::zero_duration,
            "repeat off resets position at end");
        CHECK(!IsPlaying(fixture),
            "repeat off reports stopped at end");
        CHECK(fixture.Backend->PlayCalls == 1,
            "repeat off does not replay at end");
        CHECK(!fixture.Backend->TransportStatusUpdates.empty()
                && !fixture.Backend->TransportStatusUpdates.back(),
            "repeat off clears transport");
        CHECK(fixture.Events->Count<Playback::StateSaveRequestedEvent>()
                == saves + 1,
            "repeat off requests final state save");
        CHECK(fixture.Events->Count<Playback::StateChangedEvent>()
                > changes,
            "repeat off raises final state change");
    }
}

void TestSeekPositionAndDuration() {
    auto backend = std::make_unique<FakePlaybackBackend>();
    backend->Duration = Seconds(120);
    Fixture fixture = CreateFixture(std::move(backend));
    const auto first = Track("A");
    Run(fixture, fixture.Engine->SetQueue({first}));
    const auto selected = Run(
        fixture,
        fixture.Engine->SelectTrack(first, false, Seconds(5)));
    CHECK(selected == Playback::PlaybackSelectionResult::LoadStarted,
        "seek fixture starts load");
    CHECK(!Run(fixture, fixture.Engine->SeekToFraction(0.5)),
        "fraction seek is unavailable before open");
    CHECK(!Run(fixture, fixture.Engine->SeekBy(Seconds(5))),
        "relative seek is unavailable before open");
    fixture.Backend->RaiseMediaOpened();
    Pump(fixture);
    CHECK(fixture.Engine->Snapshot()->position == Seconds(5),
        "pending initial seek is applied");
    CHECK(fixture.Backend->PositionRequests.back() == Seconds(5),
        "initial seek reaches backend");
    CHECK(Run(fixture, fixture.Engine->SeekToFraction(0.25)),
        "fraction seek succeeds after open");
    CHECK(fixture.Engine->Snapshot()->position == Seconds(30),
        "fraction seek maps to duration");
    CHECK(Run(fixture, fixture.Engine->SeekToFraction(-1)),
        "negative fraction seek is clamped");
    CHECK(fixture.Engine->Snapshot()->position
            == Playback::zero_duration,
        "negative fraction maps to zero");
    CHECK(Run(fixture, fixture.Engine->SeekToFraction(2)),
        "fraction above one is clamped");
    CHECK(fixture.Engine->Snapshot()->position == Seconds(120),
        "fraction above one maps to duration");
    CHECK(Run(fixture, fixture.Engine->SeekBy(Seconds(5))),
        "positive relative seek succeeds");
    CHECK(fixture.Engine->Snapshot()->position == Seconds(120),
        "positive relative seek clamps to duration");
    CHECK(Run(fixture, fixture.Engine->SeekBy(Seconds(-20))),
        "negative relative seek succeeds");
    CHECK(fixture.Engine->Snapshot()->position == Seconds(100),
        "negative relative seek subtracts");
    CHECK(Run(fixture, fixture.Engine->SeekBy(Seconds(-200))),
        "large negative seek is clamped");
    CHECK(fixture.Engine->Snapshot()->position
            == Playback::zero_duration,
        "large negative seek maps to zero");

    fixture.Backend->TrySetPositionSucceeds = false;
    CHECK(Run(fixture, fixture.Engine->SeekBy(Seconds(10))),
        "seek reports attempted backend call");
    CHECK(fixture.Engine->Snapshot()->position
            == Playback::zero_duration,
        "failed backend seek keeps engine position");
    fixture.Backend->TrySetPositionSucceeds = true;

    const auto position_events =
        fixture.Events->Count<Playback::PositionUpdatedEvent>();
    const auto duration_events =
        fixture.Events->Count<Playback::DurationUpdatedEvent>();
    fixture.Backend->RaisePosition(Seconds(-5));
    Pump(fixture);
    CHECK(fixture.Engine->Snapshot()->position
            == Playback::zero_duration,
        "negative backend position clamps to zero");
    CHECK(fixture.Events->Count<Playback::PositionUpdatedEvent>()
            == position_events + 1,
        "position event is emitted");
    fixture.Backend->RaisePosition(Seconds(150));
    Pump(fixture);
    CHECK(fixture.Engine->Snapshot()->position == Seconds(120),
        "backend position clamps to duration");
    fixture.Backend->Duration = Seconds(180);
    fixture.Backend->RaiseDuration(Seconds(180));
    Pump(fixture);
    CHECK(fixture.Engine->Snapshot()->duration == Seconds(180),
        "duration update is applied");
    CHECK(fixture.Events->Count<Playback::DurationUpdatedEvent>()
            == duration_events + 1,
        "duration event reports new value");
    fixture.Backend->RaiseDuration(Playback::zero_duration);
    Pump(fixture);
    CHECK(fixture.Engine->Snapshot()->duration == Seconds(180),
        "zero duration update is ignored");
    fixture.Backend->RaiseDuration(Playback::PlaybackDuration::max());
    Pump(fixture);
    CHECK(fixture.Engine->Snapshot()->duration == Seconds(180),
        "max duration update is ignored");
    fixture.Backend->RaisePosition(Seconds(90));
    Pump(fixture);
    CHECK(std::abs(
            fixture.Engine->Snapshot()->progress_value - 500.0)
            < 0.000001,
        "progress maps position to 0..1000");
}

void TestPlaybackStateAndPreferences() {
    auto backend = std::make_unique<FakePlaybackBackend>();
    backend->Duration = Seconds(10);
    Fixture fixture = CreateFixture(
        std::move(backend),
        Playback::RepeatMode::All,
        false,
        {},
        0.5,
        true);
    const auto first = Track("A");
    Run(fixture, fixture.Engine->SetQueue({first}));
    SelectAndOpen(fixture, first);

    const auto playing_changes =
        fixture.Events->Count<Playback::PlayingChangedEvent>();
    const auto transport_updates =
        fixture.Backend->TransportStatusUpdates.size();
    fixture.Backend->RaisePlaybackState(
        Playback::PlaybackBackendState::Playing);
    Pump(fixture);
    CHECK(IsPlaying(fixture), "playing state reaches engine");
    CHECK(fixture.Events->Count<Playback::PlayingChangedEvent>()
            == playing_changes + 1,
        "playing change reports start");
    CHECK(fixture.Backend->TransportStatusUpdates.size()
            == transport_updates + 1,
        "playing updates transport once");
    const auto changes_after_play =
        fixture.Events->Count<Playback::StateChangedEvent>();
    fixture.Backend->RaisePlaybackState(
        Playback::PlaybackBackendState::Playing);
    Pump(fixture);
    CHECK(fixture.Events->Count<Playback::StateChangedEvent>()
            == changes_after_play,
        "duplicate playing state is ignored");
    CHECK(fixture.Events->Count<Playback::PlayingChangedEvent>()
            == playing_changes + 1,
        "duplicate playing state does not fire event");
    fixture.Backend->RaisePlaybackState(
        Playback::PlaybackBackendState::Paused);
    Pump(fixture);
    CHECK(!IsPlaying(fixture), "paused state reaches engine");
    CHECK(fixture.Events->Count<Playback::PlayingChangedEvent>()
            == playing_changes + 2,
        "playing change reports pause");
    fixture.Backend->RaisePlaybackState(
        Playback::PlaybackBackendState::None);
    Pump(fixture);
    CHECK(!IsPlaying(fixture), "none state keeps engine paused");
    CHECK(fixture.Events->Count<Playback::PlayingChangedEvent>()
            == playing_changes + 2,
        "none state does not duplicate pause event");

    const auto state_before_volume =
        fixture.Events->Count<Playback::StateChangedEvent>();
    Run(fixture, fixture.Engine->SetVolume(-1));
    CHECK(fixture.Engine->Snapshot()->volume == 0.0
            && fixture.Backend->Volume == 0.0,
        "set volume clamps to zero");
    CHECK(!fixture.Engine->Snapshot()->is_muted
            && !fixture.Backend->IsMuted,
        "set volume clears mute");
    CHECK(fixture.Events->Count<Playback::StateChangedEvent>()
            > state_before_volume,
        "volume update raises state change");
    Run(fixture, fixture.Engine->ToggleMute());
    CHECK(fixture.Engine->Snapshot()->is_muted
            && fixture.Backend->IsMuted,
        "mute toggles on");
    Run(fixture, fixture.Engine->SetVolume(0.35));
    CHECK(std::abs(fixture.Engine->Snapshot()->volume - 0.35)
            < 0.000001,
        "set volume stores value");
    CHECK(std::abs(fixture.Backend->Volume - 0.35) < 0.000001,
        "set volume applies to backend");
    CHECK(!fixture.Engine->Snapshot()->is_muted
            && !fixture.Backend->IsMuted,
        "volume change unmutes backend");
    Run(fixture, fixture.Engine->ToggleShuffle());
    CHECK(fixture.Engine->Snapshot()->shuffle,
        "shuffle toggles on");
    Run(fixture, fixture.Engine->ToggleShuffle());
    CHECK(!fixture.Engine->Snapshot()->shuffle,
        "shuffle toggles off");
}

void TestMediaFailureAndQueueMutation() {
    auto backend = std::make_unique<FakePlaybackBackend>();
    backend->Duration = Seconds(10);
    Fixture fixture = CreateFixture(std::move(backend));
    const auto first = Track("A");
    const auto second = Track("B");
    Run(fixture, fixture.Engine->SetQueue({first, second}));
    SelectAndOpen(fixture, first, true);

    const auto changes =
        fixture.Events->Count<Playback::StateChangedEvent>();
    fixture.Backend->RaiseMediaFailed("decode failed");
    Pump(fixture);
    CHECK(!IsPlaying(fixture),
        "media failure stops playback state");
    CHECK(!IsBusy(fixture), "media failure clears busy state");
    CHECK(fixture.Events->Count<Playback::PlaybackFailedEvent>() == 1,
        "media failure forwards message");
    const auto failed = std::find_if(
        fixture.Events->Events.begin(),
        fixture.Events->Events.end(),
        [](const Playback::PlaybackEvent& event) {
            return std::holds_alternative<Playback::PlaybackFailedEvent>(
                event);
        });
    if (failed != fixture.Events->Events.end()) {
        const auto& event =
            std::get<Playback::PlaybackFailedEvent>(*failed);
        CHECK(event.message == "decode failed",
            "media failure message matches");
        CHECK(event.track.has_value() && *event.track == first,
            "media failure reports current track");
    }
    CHECK(fixture.Events->Count<Playback::StateChangedEvent>()
            > changes,
        "media failure raises state change");

    const auto clear_calls = fixture.Backend->ClearSourceCalls;
    Run(fixture, fixture.Engine->SetQueue({second}));
    CHECK(fixture.Engine->Snapshot()->TrackCount() == 1
            && fixture.Engine->Snapshot()->tracks->front() == second,
        "queue replacement keeps new track");
    CHECK(!fixture.Engine->Snapshot()->current_track.has_value(),
        "removing current track clears current");
    CHECK(fixture.Backend->ClearSourceCalls == clear_calls + 1,
        "removing current track clears backend");
    CHECK(fixture.Engine->Snapshot()->position
                == Playback::zero_duration
            && fixture.Engine->Snapshot()->duration
                == Playback::zero_duration,
        "removing current resets timing");
    CHECK(!IsBusy(fixture),
        "removing current clears busy state");

    SelectAndOpen(fixture, second);
    Run(fixture, fixture.Engine->SetQueue({second}));
    CHECK(CurrentId(fixture) == second.id,
        "keeping current track in queue preserves it");
    Run(fixture, fixture.Engine->ClearQueue());
    CHECK(fixture.Engine->Snapshot()->TrackCount() == 0
            && !fixture.Engine->Snapshot()->current_track.has_value(),
        "clear queue resets library state");
    CHECK(fixture.Backend->ClearSourceCalls == clear_calls + 2,
        "clear queue clears backend source");
}

void TestSystemTransportAndDispose() {
    auto backend = std::make_unique<FakePlaybackBackend>();
    backend->Duration = Seconds(10);
    Fixture fixture = CreateFixture(std::move(backend));
    const auto first = Track("A");
    const auto second = Track("B");
    Run(fixture, fixture.Engine->SetQueue({first, second}));
    SelectAndOpen(fixture, first, true);

    fixture.Backend->RequestNext();
    Pump(fixture);
    CHECK(CurrentId(fixture) == second.id,
        "system next selects next track");
    CHECK(fixture.Backend->SetSourceCalls.back() == second.file_path,
        "system next loads next source");
    fixture.Backend->RaiseMediaOpened();
    Pump(fixture);
    CHECK(IsPlaying(fixture), "system next autoplays after open");
    fixture.Backend->RequestPrevious();
    Pump(fixture);
    CHECK(CurrentId(fixture) == first.id,
        "system previous selects previous track");
    CHECK(fixture.Backend->SetSourceCalls.back() == first.file_path,
        "system previous loads previous source");
    fixture.Backend->RaiseMediaOpened();
    Pump(fixture);

    const auto state_changes =
        fixture.Events->Count<Playback::StateChangedEvent>();
    auto* raw_backend = fixture.Backend;
    fixture.Engine.reset();
    CHECK(raw_backend->DisposeCalls == 1,
        "engine destruction releases backend once");
    raw_backend->RaisePlaybackState(
        Playback::PlaybackBackendState::Paused);
    raw_backend->RaisePosition(Seconds(5));
    raw_backend->RaiseDuration(Seconds(2));
    raw_backend->RaiseMediaFailed("late failure");
    raw_backend->RaiseMediaEnded();
    Pump(fixture);
    CHECK(fixture.Events->Count<Playback::StateChangedEvent>()
            == state_changes,
        "destroyed engine ignores backend events");
}

void TestCorrectedBehaviorAndCoalescing() {
    auto random = std::make_shared<SequenceRandom>();
    auto backend = std::make_unique<FakePlaybackBackend>();
    backend->Duration = Seconds(10);
    Fixture fixture = CreateFixture(
        std::move(backend),
        Playback::RepeatMode::Off,
        true,
        random,
        0.8,
        false);
    const auto first = Track("A");
    Run(fixture, fixture.Engine->SetQueue({first}));

    const auto saves_before_select =
        fixture.Events->Count<Playback::StateSaveRequestedEvent>();
    const auto selected =
        Run(fixture, fixture.Engine->SelectTrack(first, true));
    CHECK(selected == Playback::PlaybackSelectionResult::LoadStarted,
        "single-track selection starts loading");
    CHECK(fixture.Events->Count<Playback::StateSaveRequestedEvent>()
            == saves_before_select + 1,
        "new selection immediately requests state save before media open");
    CHECK(CurrentId(fixture) == first.id,
        "new selection becomes current before media open");
    fixture.Backend->RaiseMediaOpened();
    Pump(fixture);
    const auto source_calls = fixture.Backend->SetSourceCalls.size();
    CHECK(!Run(fixture, fixture.Engine->Next()),
        "single-track shuffle off manual next stops at queue end");
    CHECK(CurrentId(fixture) == first.id,
        "single-track shuffle off keeps current track");
    CHECK(fixture.Backend->SetSourceCalls.size() == source_calls,
        "single-track shuffle off does not reload current track");
    const auto plays = fixture.Backend->PlayCalls;
    fixture.Backend->RaiseMediaEnded();
    Pump(fixture);
    CHECK(!IsPlaying(fixture),
        "single-track shuffle off media end stops playback");
    CHECK(fixture.Backend->PlayCalls == plays,
        "single-track shuffle off media end does not replay");
    Run(fixture, fixture.Engine->CycleRepeatMode());
    CHECK(Run(fixture, fixture.Engine->Next()),
        "single-track shuffle all wraps to current track");

    const auto position_events_before =
        fixture.Events->Count<Playback::PositionUpdatedEvent>();
    fixture.Engine->PostBackendEvent(
        Playback::PositionChangedEvent{Milliseconds(10)});
    fixture.Engine->PostBackendEvent(
        Playback::PositionChangedEvent{Milliseconds(20)});
    fixture.Engine->PostBackendEvent(
        Playback::PositionChangedEvent{Milliseconds(30)});
    Pump(fixture);
    CHECK(fixture.Events->Count<Playback::PositionUpdatedEvent>()
            == position_events_before + 1,
        "adjacent position events coalesce in the mailbox");
    CHECK(fixture.Engine->Snapshot()->position == Milliseconds(30),
        "coalesced position keeps latest value");
}

void TestMultithreadedApiAndBackendEvents() {
    auto backend_owner = std::make_shared<FakePlaybackBackend>();
    backend_owner->Duration = Seconds(10);
    auto* backend = backend_owner.get();
    Playback::PlaybackOptions options;
    options.volume = 0.8;
    Playback::PlaybackEngine engine(backend_owner, options);

    engine.SetQueue({Track("A"), Track("B"), Track("C")}).get();
    CHECK(engine.SelectTrack(Track("A"), true).get()
            == Playback::PlaybackSelectionResult::LoadStarted,
        "threaded engine starts source load");
    backend->RaiseMediaOpened();
    engine.Flush().get();
    CHECK(engine.Snapshot()->current_track.has_value(),
        "backend event from main thread opens current track");

    constexpr int thread_count = 8;
    constexpr int commands_per_thread = 25;
    std::vector<std::thread> producers;
    producers.reserve(thread_count);
    for (int thread_index = 0; thread_index < thread_count; ++thread_index) {
        producers.emplace_back([&engine, thread_index] {
            for (int command_index = 0;
                 command_index < commands_per_thread;
                 ++command_index) {
                const auto value =
                    static_cast<double>(
                        (thread_index * commands_per_thread
                            + command_index)
                        % 101)
                    / 100.0;
                engine.SetVolume(value).get();
            }
        });
    }
    for (auto& producer : producers) {
        producer.join();
    }
    engine.SetVolume(0.42).get();
    CHECK(std::abs(engine.Snapshot()->volume - 0.42) < 0.000001,
        "concurrent producers complete without corrupting snapshot");

    std::vector<std::thread> backend_threads;
    backend_threads.reserve(thread_count);
    for (int index = 0; index < thread_count; ++index) {
        backend_threads.emplace_back([backend, index] {
            backend->RaisePosition(Seconds(index + 1));
        });
    }
    for (auto& thread : backend_threads) {
        thread.join();
    }
    engine.Flush().get();
    const auto snapshot = engine.Snapshot();
    CHECK(snapshot->position >= Seconds(1)
            && snapshot->position <= Seconds(8),
        "backend events from arbitrary threads update snapshot safely");
    backend->RaisePosition(Milliseconds(777));
    engine.Flush().get();
    CHECK(engine.Snapshot()->position == Milliseconds(777),
        "flush observes final backend event");
}

} // namespace

int main() {
    TestQueueAndEmptyOperations();
    TestSelectionOpenReopenAndPendingSeek();
    TestLoadingRaceAndFailures();
    TestTogglePlayPauseAndEndReset();
    TestLinearNavigationAndPreviousThreshold();
    TestRepeatModesAndWrap();
    TestShuffleHistoryAndReset();
    TestMediaEndedBehavior();
    TestSeekPositionAndDuration();
    TestPlaybackStateAndPreferences();
    TestMediaFailureAndQueueMutation();
    TestSystemTransportAndDispose();
    TestCorrectedBehaviorAndCoalescing();
    TestMultithreadedApiAndBackendEvents();

    if (_failures == 0) {
        std::cout << "PASS " << _checks << " checks\n";
        return 0;
    }

    std::cerr << "FAILED " << _failures << " of " << _checks
              << " checks\n";
    return 1;
}
