// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "PlaybackCoordinatorTestSupport.h"

#include "micatune/appcore/appcore.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace AppCore = micatune::appcore;
namespace Playback = micatune::playback;
namespace Runtime = micatune::runtime;

namespace {

using MicaTune::AppCore::Tests::DurationFromSeconds;
using MicaTune::AppCore::Tests::FailingConfigStore;
using MicaTune::AppCore::Tests::FakePlaybackBackend;
using MicaTune::AppCore::Tests::MakeTrack;
using MicaTune::AppCore::Tests::ManualClock;
using MicaTune::AppCore::Tests::ManualPlaybackExecutor;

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

#define CHECK(condition) Check((condition), #condition, __LINE__)

bool Near(double left, double right) {
    return std::abs(left - right) < 0.000001;
}

double SecondsValue(Playback::PlaybackDuration duration) {
    return static_cast<double>(duration.count()) / 10'000'000.0;
}

std::string Key(std::string_view value) {
    return std::string(value);
}

void SeedPreferences(FailingConfigStore& store) {
    store.Files[Key(AppCore::kAutoExecConfigKey)] =
        "version 1\n"
        "repeat_mode All\n"
        "shuffle false\n"
        "volume 0.8\n"
        "muted false\n"
        "volume_wheel_step_percent 2\n"
        "theme_mode System\n"
        "transparency true\n"
        "accent_color \"\"\n";
}

void SeedPlayback(
    FailingConfigStore& store,
    std::optional<std::uint64_t> track_id,
    std::string_view position_seconds) {
    const std::string id_text = track_id.has_value()
        ? std::to_string(*track_id)
        : "\"\"";
    store.Files[Key(AppCore::kPlaybackStateConfigKey)] =
        "version 1\n"
        "current_track_id " + id_text + "\n"
        "position_seconds " + std::string(position_seconds) + "\n";
}

AppCore::AppPreferences ReadPreferences(
    const FailingConfigStore& store) {
    const auto& text =
        store.Files.at(Key(AppCore::kAutoExecConfigKey));
    const auto parsed = AppCore::ParseAutoExecConfig(text);
    CHECK(parsed.IsOk());
    return parsed.IsOk()
        ? parsed.Value()
        : AppCore::AppPreferences{};
}

AppCore::AppPlaybackState ReadPlayback(
    const FailingConfigStore& store) {
    const auto& text =
        store.Files.at(Key(AppCore::kPlaybackStateConfigKey));
    const auto parsed = AppCore::ParsePlaybackStateConfig(text);
    CHECK(parsed.IsOk());
    return parsed.IsOk()
        ? parsed.Value()
        : AppCore::AppPlaybackState{};
}

void TestStartupRestoreAndPreferences() {
    {
        FailingConfigStore store;
        store.Files[Key(AppCore::kAutoExecConfigKey)] =
            "version 1\n"
            "repeat_mode One\n"
            "shuffle true\n"
            "volume 0.35\n"
            "muted true\n"
            "volume_wheel_step_percent 150\n"
            "theme_mode Dark\n"
            "transparency false\n"
            "accent_color #0078d4\n";
        SeedPlayback(store, 2, "42.5");

        AppCore::ConfigFacade config(store);
        auto backend = std::make_shared<FakePlaybackBackend>();
        auto executor = std::make_shared<ManualPlaybackExecutor>();
        auto clock = std::make_shared<ManualClock>();
        std::vector<AppCore::SaveResult> saves;
        auto coordinator = std::make_unique<AppCore::PlaybackCoordinator>(
            config,
            backend,
            executor,
            clock,
            [&saves](const AppCore::SaveResult& result) {
                saves.push_back(result);
            });

        const auto preferences = coordinator->Preferences();
        CHECK(preferences.repeat_mode == Playback::RepeatMode::One);
        CHECK(preferences.shuffle);
        CHECK(Near(preferences.volume, 0.35));
        CHECK(preferences.is_muted);
        CHECK(Near(preferences.volume_wheel_step_percent, 100.0));
        CHECK(preferences.theme_mode == AppCore::AppThemeMode::Dark);
        CHECK(!preferences.transparency_enabled);
        CHECK(preferences.accent_color_hex
                == std::optional<std::string>{"#0078D4"});

        CHECK(Near(backend->Volume, 0.35));
        CHECK(backend->IsMuted);
        const auto initial_snapshot = coordinator->Snapshot();
        CHECK(initial_snapshot != nullptr);
        if (initial_snapshot != nullptr) {
            CHECK(!initial_snapshot->is_playing);
            CHECK(initial_snapshot->shuffle);
            CHECK(initial_snapshot->repeat_mode
                    == Playback::RepeatMode::One);
            CHECK(Near(initial_snapshot->volume, 0.35));
            CHECK(initial_snapshot->is_muted);
        }

        CHECK(store.AttemptsFor(AppCore::kAutoExecConfigKey) == 0);
        CHECK(store.AttemptsFor(AppCore::kPlaybackStateConfigKey) == 0);

        const std::vector<Playback::TrackData> tracks{
            MakeTrack(1, "One"),
            MakeTrack(2, "Two"),
            MakeTrack(3, "Three")};
        const auto restore = coordinator->Restore(tracks);
        CHECK(coordinator->IsRestored());
        CHECK(restore.preferences.loaded_from_store);
        CHECK(restore.playback_state.loaded_from_store);
        CHECK(!restore.preferences.error.has_value());
        CHECK(!restore.playback_state.error.has_value());
        CHECK(Near(
            restore.preferences.value.volume_wheel_step_percent,
            100.0));
        CHECK(restore.selected_track_id
                == std::optional<Playback::TrackId>{
                    Playback::TrackId{2}});
        CHECK(Near(restore.selected_position_seconds, 42.5));
        CHECK(restore.selected_saved_track);

        executor->RunAll();
        CHECK(backend->LoadSourceCalls.size() == 1);
        if (!backend->LoadSourceCalls.empty()) {
            CHECK(backend->LoadSourceCalls.front().id.value == 2);
        }
        CHECK(backend->PlayCalls == 0);
        CHECK(store.AttemptsFor(AppCore::kPlaybackStateConfigKey) == 0);

        auto snapshot = coordinator->Snapshot();
        CHECK(snapshot != nullptr);
        if (snapshot != nullptr) {
            CHECK(snapshot->current_track.has_value());
            CHECK(snapshot->current_track.has_value()
                && snapshot->current_track->id.value == 2);
            CHECK(snapshot->is_busy);
            CHECK(!snapshot->is_playing);
        }

        backend->Duration = DurationFromSeconds(60.0);
        backend->RaiseMediaOpened();
        executor->RunAll();
        snapshot = coordinator->Snapshot();
        CHECK(snapshot != nullptr);
        if (snapshot != nullptr) {
            CHECK(!snapshot->is_busy);
            CHECK(!snapshot->is_playing);
            CHECK(Near(SecondsValue(snapshot->position), 42.5));
        }
        CHECK(!backend->PositionRequests.empty());
        if (!backend->PositionRequests.empty()) {
            CHECK(backend->PositionRequests.back()
                    == DurationFromSeconds(42.5));
        }
        CHECK(backend->PlayCalls == 0);
        CHECK(store.AttemptsFor(AppCore::kPlaybackStateConfigKey) == 0);
        CHECK(saves.empty());

        coordinator->Dispose();
    }

    {
        FailingConfigStore store;
        AppCore::ConfigFacade config(store);
        auto backend = std::make_shared<FakePlaybackBackend>();
        auto executor = std::make_shared<ManualPlaybackExecutor>();
        auto coordinator = std::make_unique<AppCore::PlaybackCoordinator>(
            config,
            backend,
            executor,
            std::make_shared<ManualClock>());

        CHECK(coordinator->Preferences() == AppCore::AppPreferences{});
        CHECK(store.SuccessfulWritesFor(
                  AppCore::kAutoExecConfigKey) == 1);
        CHECK(store.SuccessfulWritesFor(
                  AppCore::kPlaybackStateConfigKey) == 1);

        const auto restore = coordinator->Restore({});
        CHECK(!restore.selected_track_id.has_value());
        CHECK(!restore.selected_saved_track);
        executor->RunAll();
        CHECK(backend->LoadSourceCalls.empty());
        CHECK(backend->PlayCalls == 0);
        const auto snapshot = coordinator->Snapshot();
        CHECK(snapshot != nullptr);
        CHECK(snapshot != nullptr
            && !snapshot->current_track.has_value());
        coordinator->Dispose();
    }

    {
        FailingConfigStore store;
        store.Files[Key(AppCore::kAutoExecConfigKey)] =
            "version 1\n"
            "volume 5\n"
            "volume_wheel_step_percent -10\n"
            "accent_color invalid\n";
        SeedPlayback(store, 99, "12.5");

        AppCore::ConfigFacade config(store);
        auto backend = std::make_shared<FakePlaybackBackend>();
        auto executor = std::make_shared<ManualPlaybackExecutor>();
        auto coordinator = std::make_unique<AppCore::PlaybackCoordinator>(
            config,
            backend,
            executor,
            std::make_shared<ManualClock>());

        const auto preferences = coordinator->Preferences();
        CHECK(Near(preferences.volume, 1.0));
        CHECK(Near(preferences.volume_wheel_step_percent, 0.0));
        CHECK(!preferences.accent_color_hex.has_value());

        const std::vector<Playback::TrackData> tracks{
            MakeTrack(1, "One"),
            MakeTrack(2, "Two")};
        const auto restore = coordinator->Restore(tracks);
        CHECK(restore.selected_track_id
                == std::optional<Playback::TrackId>{
                    Playback::TrackId{1}});
        CHECK(Near(restore.selected_position_seconds, 0.0));
        CHECK(!restore.selected_saved_track);

        executor->RunAll();
        CHECK(backend->LoadSourceCalls.size() == 1);
        if (!backend->LoadSourceCalls.empty()) {
            CHECK(backend->LoadSourceCalls.front().id.value == 1);
        }
        backend->Duration = DurationFromSeconds(10.0);
        backend->RaiseMediaOpened();
        executor->RunAll();
        CHECK(backend->PlayCalls == 0);
        CHECK(store.AttemptsFor(AppCore::kPlaybackStateConfigKey) == 0);
        coordinator->Dispose();
    }

    {
        FailingConfigStore store;
        SeedPreferences(store);
        SeedPlayback(store, 1, "50");

        AppCore::ConfigFacade config(store);
        auto backend = std::make_shared<FakePlaybackBackend>();
        auto executor = std::make_shared<ManualPlaybackExecutor>();
        auto coordinator = std::make_unique<AppCore::PlaybackCoordinator>(
            config,
            backend,
            executor,
            std::make_shared<ManualClock>());

        const std::vector<Playback::TrackData> tracks{
            MakeTrack(1, "One")};
        static_cast<void>(coordinator->Restore(tracks));
        executor->RunAll();
        backend->Duration = DurationFromSeconds(10.0);
        backend->RaiseMediaOpened();
        executor->RunAll();

        const auto snapshot = coordinator->Snapshot();
        CHECK(snapshot != nullptr);
        if (snapshot != nullptr) {
            CHECK(Near(SecondsValue(snapshot->position), 9.95));
        }
        CHECK(!backend->PositionRequests.empty());
        if (!backend->PositionRequests.empty()) {
            CHECK(backend->PositionRequests.back().count()
                    == 99'500'000);
        }
        CHECK(backend->PlayCalls == 0);
        coordinator->Dispose();
    }
}

void TestPreferencePersistenceAndFailureRetention() {
    FailingConfigStore store;
    SeedPreferences(store);
    SeedPlayback(store, std::nullopt, "0");

    AppCore::ConfigFacade config(store);
    auto backend = std::make_shared<FakePlaybackBackend>();
    auto executor = std::make_shared<ManualPlaybackExecutor>();
    auto clock = std::make_shared<ManualClock>();
    std::vector<AppCore::SaveResult> saves;
    auto coordinator = std::make_unique<AppCore::PlaybackCoordinator>(
        config,
        backend,
        executor,
        clock,
        [&saves](const AppCore::SaveResult& result) {
            saves.push_back(result);
        });

    auto saved = coordinator->SetVolume(1.5);
    CHECK(saved.IsSuccess());
    CHECK(Near(coordinator->Preferences().volume, 1.0));
    CHECK(!coordinator->Preferences().is_muted);
    CHECK(Near(ReadPreferences(store).volume, 1.0));
    CHECK(Near(coordinator->Snapshot()->volume, 0.8));
    executor->RunAll();
    CHECK(Near(coordinator->Snapshot()->volume, 1.0));
    CHECK(Near(backend->Volume, 1.0));
    CHECK(!backend->IsMuted);

    CHECK(coordinator->SetVolumeWheelStepPercent(-5).IsSuccess());
    CHECK(Near(
        coordinator->Preferences().volume_wheel_step_percent,
        0.0));
    CHECK(Near(
        ReadPreferences(store).volume_wheel_step_percent,
        0.0));

    CHECK(coordinator->SetVolumeWheelStepPercent(250).IsSuccess());
    CHECK(Near(
        coordinator->Preferences().volume_wheel_step_percent,
        100.0));

    CHECK(coordinator->SetVolumeWheelStepPercent(
              std::numeric_limits<double>::quiet_NaN())
              .IsSuccess());
    CHECK(Near(
        coordinator->Preferences().volume_wheel_step_percent,
        2.0));

    CHECK(coordinator->ToggleMute().IsSuccess());
    CHECK(coordinator->Preferences().is_muted);
    CHECK(ReadPreferences(store).is_muted);
    executor->RunAll();
    CHECK(coordinator->Snapshot()->is_muted);
    CHECK(backend->IsMuted);

    CHECK(coordinator->ToggleShuffle().IsSuccess());
    CHECK(coordinator->Preferences().shuffle);
    executor->RunAll();
    CHECK(coordinator->Snapshot()->shuffle);

    CHECK(coordinator->CycleRepeatMode().IsSuccess());
    executor->RunAll();
    CHECK(coordinator->Snapshot()->repeat_mode
            == Playback::RepeatMode::One);
    CHECK(ReadPreferences(store).repeat_mode
            == Playback::RepeatMode::One);

    CHECK(coordinator->CycleRepeatMode().IsSuccess());
    executor->RunAll();
    CHECK(coordinator->Snapshot()->repeat_mode
            == Playback::RepeatMode::Off);

    CHECK(coordinator->CycleRepeatMode().IsSuccess());
    executor->RunAll();
    CHECK(coordinator->Snapshot()->repeat_mode
            == Playback::RepeatMode::All);

    CHECK(coordinator->SetThemeMode(AppCore::AppThemeMode::Dark)
              .IsSuccess());
    CHECK(coordinator->SetTransparencyEnabled(false).IsSuccess());
    CHECK(coordinator->SetAccentColor("112233").IsSuccess());
    auto written = ReadPreferences(store);
    CHECK(written.theme_mode == AppCore::AppThemeMode::Dark);
    CHECK(!written.transparency_enabled);
    CHECK(written.accent_color_hex
            == std::optional<std::string>{"#112233"});

    CHECK(coordinator->SetAccentColor(std::nullopt).IsSuccess());
    CHECK(!ReadPreferences(store).accent_color_hex.has_value());

    const int callback_count = static_cast<int>(saves.size());
    store.FailWrites.insert(Key(AppCore::kAutoExecConfigKey));
    const auto first_failure = coordinator->SetVolume(0.25);
    CHECK(!first_failure.IsSuccess());
    CHECK(first_failure.scope == AppCore::SaveScope::Preferences);
    CHECK(first_failure.ShouldNotify());
    CHECK(!first_failure.IsRepeatedFailure());
    CHECK(Near(coordinator->Preferences().volume, 0.25));
    CHECK(!coordinator->Preferences().is_muted);
    CHECK(Near(ReadPreferences(store).volume, 1.0));

    const auto second_failure =
        coordinator->SetThemeMode(AppCore::AppThemeMode::Light);
    CHECK(!second_failure.IsSuccess());
    CHECK(!second_failure.ShouldNotify());
    CHECK(second_failure.IsRepeatedFailure());
    CHECK(coordinator->Preferences().theme_mode
            == AppCore::AppThemeMode::Light);

    const auto third_failure =
        coordinator->SetTransparencyEnabled(false);
    CHECK(!third_failure.IsSuccess());
    CHECK(!third_failure.ShouldNotify());
    CHECK(third_failure.IsRepeatedFailure());
    CHECK(!coordinator->Preferences().transparency_enabled);
    CHECK(static_cast<int>(saves.size()) == callback_count + 3);

    executor->RunAll();
    CHECK(Near(coordinator->Snapshot()->volume, 0.25));
    CHECK(!coordinator->Snapshot()->is_muted);
    CHECK(ReadPreferences(store).theme_mode
            == AppCore::AppThemeMode::Dark);
    CHECK(ReadPreferences(store).is_muted);
    CHECK(Near(ReadPreferences(store).volume, 1.0));

    store.FailWrites.erase(Key(AppCore::kAutoExecConfigKey));
    const auto reset_success = coordinator->SetAccentColor("445566");
    CHECK(reset_success.IsSuccess());
    written = ReadPreferences(store);
    CHECK(Near(written.volume, 0.25));
    CHECK(!written.is_muted);
    CHECK(written.theme_mode == AppCore::AppThemeMode::Light);
    CHECK(!written.transparency_enabled);
    CHECK(written.accent_color_hex
            == std::optional<std::string>{"#445566"});

    store.FailWrites.insert(Key(AppCore::kAutoExecConfigKey));
    const auto new_streak_failure = coordinator->ToggleShuffle();
    CHECK(!new_streak_failure.IsSuccess());
    CHECK(new_streak_failure.ShouldNotify());
    CHECK(!new_streak_failure.IsRepeatedFailure());
    CHECK(!coordinator->Preferences().shuffle);
    CHECK(ReadPreferences(store).shuffle);

    store.FailWrites.erase(Key(AppCore::kAutoExecConfigKey));
    CHECK(coordinator->SavePreferences().IsSuccess());
    CHECK(!ReadPreferences(store).shuffle);
}

void TestThrottlesAndImmediateSaves() {
    FailingConfigStore store;
    SeedPreferences(store);
    SeedPlayback(store, 1, "0");

    AppCore::ConfigFacade config(store);
    auto backend = std::make_shared<FakePlaybackBackend>();
    auto executor = std::make_shared<ManualPlaybackExecutor>();
    auto clock = std::make_shared<ManualClock>();
    auto coordinator = std::make_unique<AppCore::PlaybackCoordinator>(
        config,
        backend,
        executor,
        clock);

    const std::vector<Playback::TrackData> tracks{
        MakeTrack(1, "One"),
        MakeTrack(2, "Two")};
    static_cast<void>(coordinator->Restore(tracks));
    executor->RunAll();
    backend->Duration = DurationFromSeconds(60.0);
    backend->RaiseMediaOpened();
    executor->RunAll();
    CHECK(store.AttemptsFor(
              AppCore::kPlaybackStateConfigKey) == 0);

    auto seek = coordinator->SeekToFraction(0.25);
    CHECK(seek.wait_for(std::chrono::milliseconds{0})
            != std::future_status::ready);
    CHECK(store.AttemptsFor(
              AppCore::kPlaybackStateConfigKey) == 0);
    executor->RunAll();
    CHECK(seek.get());
    CHECK(Near(
        SecondsValue(coordinator->Snapshot()->position),
        15.0));
    CHECK(store.AttemptsFor(
              AppCore::kPlaybackStateConfigKey) == 1);
    CHECK(Near(ReadPlayback(store).position_seconds, 15.0));

    clock->Advance(std::chrono::milliseconds{349});
    seek = coordinator->SeekToFraction(0.5);
    executor->RunAll();
    CHECK(seek.get());
    CHECK(store.AttemptsFor(
              AppCore::kPlaybackStateConfigKey) == 1);
    CHECK(Near(
        SecondsValue(coordinator->Snapshot()->position),
        30.0));

    clock->Advance(std::chrono::milliseconds{1});
    seek = coordinator->SeekToFraction(0.75);
    executor->RunAll();
    CHECK(seek.get());
    CHECK(store.AttemptsFor(
              AppCore::kPlaybackStateConfigKey) == 2);
    CHECK(Near(ReadPlayback(store).position_seconds, 45.0));

    clock->Advance(std::chrono::milliseconds{100});
    auto seek_by =
        coordinator->SeekBy(DurationFromSeconds(5.0));
    executor->RunAll();
    CHECK(seek_by.get());
    CHECK(store.AttemptsFor(
              AppCore::kPlaybackStateConfigKey) == 2);
    CHECK(Near(
        SecondsValue(coordinator->Snapshot()->position),
        50.0));

    clock->Advance(std::chrono::milliseconds{250});
    seek_by = coordinator->SeekBy(DurationFromSeconds(-5.0));
    executor->RunAll();
    CHECK(seek_by.get());
    CHECK(store.AttemptsFor(
              AppCore::kPlaybackStateConfigKey) == 3);
    CHECK(Near(ReadPlayback(store).position_seconds, 45.0));

    clock->Advance(std::chrono::milliseconds{4999});
    backend->RaisePosition(DurationFromSeconds(45.5));
    executor->RunAll();
    CHECK(store.AttemptsFor(
              AppCore::kPlaybackStateConfigKey) == 3);
    CHECK(Near(
        SecondsValue(coordinator->Snapshot()->position),
        45.5));

    clock->Advance(std::chrono::milliseconds{1});
    backend->RaisePosition(DurationFromSeconds(46.0));
    executor->RunAll();
    CHECK(store.AttemptsFor(
              AppCore::kPlaybackStateConfigKey) == 4);
    CHECK(Near(ReadPlayback(store).position_seconds, 46.0));

    static_cast<void>(coordinator->TogglePlayPause());
    executor->RunAll();
    CHECK(coordinator->Snapshot()->is_playing);
    CHECK(backend->PlayCalls == 1);

    clock->Advance(std::chrono::milliseconds{100});
    static_cast<void>(coordinator->TogglePlayPause());
    executor->RunAll();
    CHECK(!coordinator->Snapshot()->is_playing);
    CHECK(store.AttemptsFor(
              AppCore::kPlaybackStateConfigKey) == 5);
    CHECK(Near(ReadPlayback(store).position_seconds, 46.0));

    clock->Advance(std::chrono::milliseconds{100});
    auto selection =
        coordinator->SelectTrack(tracks[1], false);
    executor->RunAll();
    CHECK(selection.get() == Playback::PlaybackSelectionResult::LoadStarted);
    CHECK(store.AttemptsFor(
              AppCore::kPlaybackStateConfigKey) == 6);
    auto written = ReadPlayback(store);
    CHECK(written.current_track_id
            == std::optional<Playback::TrackId>{
                Playback::TrackId{2}});
    CHECK(Near(written.position_seconds, 0.0));
    CHECK(backend->PlayCalls == 1);

    backend->Duration = DurationFromSeconds(60.0);
    backend->RaiseMediaOpened();
    executor->RunAll();
    clock->Advance(std::chrono::seconds{1});
    backend->RaisePosition(DurationFromSeconds(12.0));
    executor->RunAll();
    CHECK(store.AttemptsFor(
              AppCore::kPlaybackStateConfigKey) == 6);
    CHECK(Near(
        SecondsValue(coordinator->Snapshot()->position),
        12.0));

    clock->Advance(std::chrono::milliseconds{500});
    const int playback_attempts_before_dispose =
        store.AttemptsFor(AppCore::kPlaybackStateConfigKey);
    const int preferences_attempts_before_dispose =
        store.AttemptsFor(AppCore::kAutoExecConfigKey);
    coordinator->Dispose();
    CHECK(store.AttemptsFor(AppCore::kPlaybackStateConfigKey)
            == playback_attempts_before_dispose + 1);
    CHECK(store.AttemptsFor(AppCore::kAutoExecConfigKey)
            == preferences_attempts_before_dispose + 1);
    written = ReadPlayback(store);
    CHECK(written.current_track_id
            == std::optional<Playback::TrackId>{
                Playback::TrackId{2}});
    CHECK(Near(written.position_seconds, 12.0));
    CHECK(backend->DisposeCalls == 1);
    CHECK(coordinator->IsDisposed());
    CHECK(coordinator->Snapshot() == nullptr);

    coordinator->Dispose();
    CHECK(backend->DisposeCalls == 1);
    CHECK(store.AttemptsFor(AppCore::kPlaybackStateConfigKey)
            == playback_attempts_before_dispose + 1);

    const auto disposed_preference = coordinator->SetVolume(0.2);
    CHECK(!disposed_preference.IsSuccess());
    CHECK(disposed_preference.scope
            == AppCore::SaveScope::Preferences);
    CHECK(disposed_preference.error.code
            == Runtime::ErrorCode::Unavailable);
    const auto disposed_state = coordinator->SaveState();
    CHECK(!disposed_state.IsSuccess());
    CHECK(!disposed_state.playback_state.IsSuccess());
    CHECK(!disposed_state.preferences.IsSuccess());
    auto disposed_selection =
        coordinator->SelectTrack(tracks[0], true);
    CHECK(disposed_selection.get()
            == Playback::PlaybackSelectionResult::Superseded);
    CHECK(backend->DisposeCalls == 1);
}

void TestAsyncSelectionRaceAndFailureRetry() {
    FailingConfigStore store;
    SeedPreferences(store);
    SeedPlayback(store, 1, "0");

    AppCore::ConfigFacade config(store);
    auto backend = std::make_shared<FakePlaybackBackend>();
    auto executor = std::make_shared<ManualPlaybackExecutor>();
    auto coordinator = std::make_unique<AppCore::PlaybackCoordinator>(
        config,
        backend,
        executor,
        std::make_shared<ManualClock>());

    const std::vector<Playback::TrackData> tracks{
        MakeTrack(1, "One"),
        MakeTrack(2, "Two"),
        MakeTrack(3, "Three")};
    static_cast<void>(coordinator->Restore(tracks));
    executor->RunAll();
    backend->Duration = DurationFromSeconds(60.0);
    backend->RaiseMediaOpened();
    executor->RunAll();

    backend->HoldSetSource = true;
    auto first = coordinator->SelectTrack(tracks[1], true);
    auto second = coordinator->SelectTrack(tracks[2], true);
    executor->RunAll();
    CHECK(first.get() == Playback::PlaybackSelectionResult::LoadStarted);
    CHECK(second.get() == Playback::PlaybackSelectionResult::LoadStarted);
    CHECK(backend->PendingSourceCount() == 2);
    CHECK(coordinator->Snapshot()->current_track.has_value());
    CHECK(coordinator->Snapshot()->current_track->id.value == 3);
    CHECK(coordinator->Snapshot()->is_busy);

    const auto old_version = backend->PendingSourceVersion(0);
    const auto new_version = backend->PendingSourceVersion(1);
    backend->CompletePendingSource(1);
    backend->RaiseMediaOpenedForVersion(new_version);
    executor->RunAll();

    auto snapshot = coordinator->Snapshot();
    CHECK(snapshot->current_track.has_value());
    CHECK(snapshot->current_track->id.value == 3);
    CHECK(!snapshot->is_busy);
    CHECK(snapshot->is_playing);
    CHECK(backend->ActiveSourceVersion == new_version);
    CHECK(backend->CurrentSourcePath.has_value());
    CHECK(backend->CurrentSourcePath.has_value()
        && *backend->CurrentSourcePath == tracks[2].file_path);
    CHECK(backend->PlayCalls == 1);
    auto written = ReadPlayback(store);
    CHECK(written.current_track_id
            == std::optional<Playback::TrackId>{
                Playback::TrackId{3}});

    backend->CompletePendingSource(0);
    backend->RaiseMediaOpenedForVersion(old_version);
    backend->RaiseSourceLoadFailed(old_version, "stale failure");
    executor->RunAll();
    snapshot = coordinator->Snapshot();
    CHECK(snapshot->current_track.has_value());
    CHECK(snapshot->current_track->id.value == 3);
    CHECK(snapshot->is_playing);
    CHECK(backend->ActiveSourceVersion == new_version);
    CHECK(backend->CurrentSourcePath.has_value()
        && *backend->CurrentSourcePath == tracks[2].file_path);
    CHECK(ReadPlayback(store).current_track_id
            == std::optional<Playback::TrackId>{
                Playback::TrackId{3}});

    backend->HoldSetSource = false;
    backend->LoadFailure = "open failed";
    auto failed = coordinator->SelectTrack(
        tracks[1],
        true,
        DurationFromSeconds(12.0));
    executor->RunAll();
    CHECK(failed.get()
            == Playback::PlaybackSelectionResult::LoadFailed);
    snapshot = coordinator->Snapshot();
    CHECK(snapshot->current_track.has_value());
    CHECK(snapshot->current_track->id.value == 2);
    CHECK(!snapshot->is_busy);
    CHECK(!snapshot->is_playing);
    CHECK(ReadPlayback(store).current_track_id
            == std::optional<Playback::TrackId>{
                Playback::TrackId{2}});

    backend->LoadFailure.reset();
    const int play_calls_before_retry = backend->PlayCalls;
    static_cast<void>(coordinator->TogglePlayPause());
    executor->RunAll();
    backend->RaiseMediaOpened();
    executor->RunAll();
    snapshot = coordinator->Snapshot();
    CHECK(snapshot->current_track.has_value());
    CHECK(snapshot->current_track->id.value == 2);
    CHECK(snapshot->is_playing);
    CHECK(backend->PlayCalls == play_calls_before_retry + 1);
    CHECK(!backend->PositionRequests.empty());
    if (!backend->PositionRequests.empty()) {
        CHECK(backend->PositionRequests.back()
                == DurationFromSeconds(12.0));
    }
    CHECK(Near(SecondsValue(snapshot->position), 12.0));

    backend->HoldSetSource = true;
    auto pending = coordinator->SelectTrack(tracks[0], true);
    coordinator->ClearQueue();
    executor->RunAll();
    CHECK(pending.get()
            == Playback::PlaybackSelectionResult::LoadStarted);
    snapshot = coordinator->Snapshot();
    CHECK(!snapshot->current_track.has_value());
    CHECK(!snapshot->is_busy);
    CHECK(!snapshot->is_playing);

    const auto pending_count = backend->PendingSourceCount();
    const auto pending_version =
        backend->PendingSourceVersion(pending_count - 1);
    const int play_calls_before_stale = backend->PlayCalls;
    backend->CompletePendingSource(pending_count - 1);
    backend->RaiseMediaOpenedForVersion(pending_version);
    executor->RunAll();
    CHECK(!coordinator->Snapshot()->current_track.has_value());
    CHECK(backend->PlayCalls == play_calls_before_stale);
    written = ReadPlayback(store);
    CHECK(!written.current_track_id.has_value());
    CHECK(Near(written.position_seconds, 0.0));
}

void TestSaveFailureStreaksAndRetry() {
    {
        FailingConfigStore store;
        AppCore::ConfigFacade config(store);
        store.FailWrites.insert(Key(AppCore::kAutoExecConfigKey));
        store.FailWrites.insert(Key(AppCore::kPlaybackStateConfigKey));
        store.FailWrites.insert(Key(AppCore::kLibraryConfigKey));

        const AppCore::AppPreferences preferences;
        const AppCore::AppPlaybackState playback_state;
        const AppCore::LibraryState library;

        const auto p1 = config.SavePreferences(preferences);
        CHECK(!p1.IsSuccess());
        CHECK(p1.ShouldNotify());
        CHECK(!p1.IsRepeatedFailure());
        const auto p2 = config.SavePreferences(preferences);
        CHECK(!p2.IsSuccess());
        CHECK(!p2.ShouldNotify());
        CHECK(p2.IsRepeatedFailure());

        const auto s1 = config.SavePlaybackState(playback_state);
        CHECK(!s1.IsSuccess());
        CHECK(s1.ShouldNotify());
        CHECK(!s1.IsRepeatedFailure());
        const auto s2 = config.SavePlaybackState(playback_state);
        CHECK(!s2.IsSuccess());
        CHECK(!s2.ShouldNotify());
        CHECK(s2.IsRepeatedFailure());

        const auto l1 = config.SaveLibrary(library);
        CHECK(!l1.IsSuccess());
        CHECK(l1.ShouldNotify());
        CHECK(!l1.IsRepeatedFailure());
        const auto l2 = config.SaveLibrary(library);
        CHECK(!l2.IsSuccess());
        CHECK(!l2.ShouldNotify());
        CHECK(l2.IsRepeatedFailure());

        store.FailWrites.erase(Key(AppCore::kAutoExecConfigKey));
        CHECK(config.SavePreferences(preferences).IsSuccess());
        store.FailWrites.insert(Key(AppCore::kAutoExecConfigKey));
        const auto p3 = config.SavePreferences(preferences);
        CHECK(!p3.IsSuccess());
        CHECK(p3.ShouldNotify());
        CHECK(!p3.IsRepeatedFailure());

        store.FailWrites.erase(Key(AppCore::kPlaybackStateConfigKey));
        CHECK(config.SavePlaybackState(playback_state).IsSuccess());
        const auto p4 = config.SavePreferences(preferences);
        CHECK(!p4.IsSuccess());
        CHECK(!p4.ShouldNotify());
        CHECK(p4.IsRepeatedFailure());

        store.FailWrites.clear();
        CHECK(config.SaveLibrary(library).IsSuccess());
        CHECK(config.SavePreferences(preferences).IsSuccess());
        CHECK(config.SavePlaybackState(playback_state).IsSuccess());
    }

    {
        FailingConfigStore store;
        store.FailWrites.insert(Key(AppCore::kAutoExecConfigKey));
        AppCore::ConfigFacade config(store);
        const auto loaded = config.LoadPreferences();
        CHECK(loaded.used_default);
        CHECK(!loaded.default_written);
        CHECK(loaded.error.has_value());
        const auto first_explicit =
            config.SavePreferences(AppCore::AppPreferences{});
        CHECK(!first_explicit.IsSuccess());
        CHECK(first_explicit.ShouldNotify());
        CHECK(!first_explicit.IsRepeatedFailure());
    }

    FailingConfigStore store;
    SeedPreferences(store);
    SeedPlayback(store, 1, "0");

    AppCore::ConfigFacade config(store);
    auto backend = std::make_shared<FakePlaybackBackend>();
    auto executor = std::make_shared<ManualPlaybackExecutor>();
    auto clock = std::make_shared<ManualClock>();
    std::vector<AppCore::SaveResult> saves;
    auto coordinator = std::make_unique<AppCore::PlaybackCoordinator>(
        config,
        backend,
        executor,
        clock,
        [&saves](const AppCore::SaveResult& result) {
            saves.push_back(result);
        });

    const std::vector<Playback::TrackData> tracks{
        MakeTrack(1, "One")};
    static_cast<void>(coordinator->Restore(tracks));
    executor->RunAll();
    backend->Duration = DurationFromSeconds(60.0);
    backend->RaiseMediaOpened();
    executor->RunAll();

    store.FailWrites.insert(Key(AppCore::kPlaybackStateConfigKey));
    const auto first_failure = coordinator->SavePlaybackState();
    CHECK(!first_failure.IsSuccess());
    CHECK(first_failure.scope == AppCore::SaveScope::PlaybackState);
    CHECK(first_failure.ShouldNotify());
    CHECK(!first_failure.IsRepeatedFailure());
    const auto repeated_failure = coordinator->SavePlaybackState();
    CHECK(!repeated_failure.IsSuccess());
    CHECK(!repeated_failure.ShouldNotify());
    CHECK(repeated_failure.IsRepeatedFailure());
    CHECK(coordinator->Snapshot()->current_track.has_value());
    CHECK(coordinator->Snapshot()->current_track->id.value == 1);

    store.FailWrites.erase(Key(AppCore::kPlaybackStateConfigKey));
    CHECK(coordinator->SavePlaybackState().IsSuccess());
    store.FailWrites.insert(Key(AppCore::kPlaybackStateConfigKey));
    const auto reset_failure = coordinator->SavePlaybackState();
    CHECK(!reset_failure.IsSuccess());
    CHECK(reset_failure.ShouldNotify());
    CHECK(!reset_failure.IsRepeatedFailure());
    store.FailWrites.erase(Key(AppCore::kPlaybackStateConfigKey));
    CHECK(coordinator->SavePlaybackState().IsSuccess());

    clock->Advance(std::chrono::seconds{5});
    store.FailWrites.insert(Key(AppCore::kPlaybackStateConfigKey));
    backend->RaisePosition(DurationFromSeconds(10.0));
    executor->RunAll();
    CHECK(!saves.empty());
    if (!saves.empty()) {
        CHECK(!saves.back().IsSuccess());
        CHECK(saves.back().ShouldNotify());
    }
    CHECK(Near(
        SecondsValue(coordinator->Snapshot()->position),
        10.0));

    const int attempts_after_failure =
        store.AttemptsFor(AppCore::kPlaybackStateConfigKey);
    clock->Advance(std::chrono::milliseconds{4999});
    backend->RaisePosition(DurationFromSeconds(11.0));
    executor->RunAll();
    CHECK(store.AttemptsFor(AppCore::kPlaybackStateConfigKey)
            == attempts_after_failure);
    CHECK(Near(
        SecondsValue(coordinator->Snapshot()->position),
        11.0));

    clock->Advance(std::chrono::milliseconds{1});
    store.FailWrites.erase(Key(AppCore::kPlaybackStateConfigKey));
    backend->RaisePosition(DurationFromSeconds(12.0));
    executor->RunAll();
    CHECK(store.AttemptsFor(AppCore::kPlaybackStateConfigKey)
            == attempts_after_failure + 1);
    CHECK(!saves.empty() && saves.back().IsSuccess());
    CHECK(Near(ReadPlayback(store).position_seconds, 12.0));
}

void TestRemoveClearAndDispose() {
    FailingConfigStore store;
    SeedPreferences(store);
    SeedPlayback(store, 2, "5");

    AppCore::ConfigFacade config(store);
    auto backend = std::make_shared<FakePlaybackBackend>();
    auto executor = std::make_shared<ManualPlaybackExecutor>();
    auto clock = std::make_shared<ManualClock>();
    std::vector<AppCore::SaveResult> saves;
    auto coordinator = std::make_unique<AppCore::PlaybackCoordinator>(
        config,
        backend,
        executor,
        clock,
        [&saves](const AppCore::SaveResult& result) {
            saves.push_back(result);
        });

    const std::vector<Playback::TrackData> tracks{
        MakeTrack(1, "One"),
        MakeTrack(2, "Two"),
        MakeTrack(3, "Three")};
    static_cast<void>(coordinator->Restore(tracks));
    executor->RunAll();
    backend->Duration = DurationFromSeconds(60.0);
    backend->RaiseMediaOpened();
    executor->RunAll();
    CHECK(coordinator->Snapshot()->current_track.has_value());
    CHECK(coordinator->Snapshot()->current_track->id.value == 2);
    CHECK(Near(
        SecondsValue(coordinator->Snapshot()->position),
        5.0));

    CHECK(coordinator->RemoveTrackFromQueue(
        Playback::TrackId{2}));
    executor->RunAll();
    auto snapshot = coordinator->Snapshot();
    CHECK(snapshot->tracks != nullptr);
    CHECK(snapshot->TrackCount() == 2);
    CHECK(snapshot->current_track.has_value());
    CHECK(snapshot->current_track->id.value == 3);
    CHECK(!snapshot->is_playing);
    CHECK(snapshot->is_busy);
    CHECK(backend->PlayCalls == 0);
    auto written = ReadPlayback(store);
    CHECK(written.current_track_id
            == std::optional<Playback::TrackId>{
                Playback::TrackId{3}});
    CHECK(Near(written.position_seconds, 0.0));

    backend->Duration = DurationFromSeconds(60.0);
    backend->RaiseMediaOpened();
    executor->RunAll();
    CHECK(!coordinator->Snapshot()->is_busy);
    CHECK(!coordinator->Snapshot()->is_playing);

    const int clear_calls_before_noncurrent =
        backend->ClearSourceCalls;
    CHECK(coordinator->RemoveTrackFromQueue(
        Playback::TrackId{1}));
    executor->RunAll();
    snapshot = coordinator->Snapshot();
    CHECK(snapshot->TrackCount() == 1);
    CHECK(snapshot->current_track.has_value());
    CHECK(snapshot->current_track->id.value == 3);
    CHECK(backend->ClearSourceCalls == clear_calls_before_noncurrent);
    CHECK(ReadPlayback(store).current_track_id
            == std::optional<Playback::TrackId>{
                Playback::TrackId{3}});

    const int attempts_before_missing =
        store.AttemptsFor(AppCore::kPlaybackStateConfigKey);
    CHECK(!coordinator->RemoveTrackFromQueue(
        Playback::TrackId{99}));
    executor->RunAll();
    CHECK(store.AttemptsFor(AppCore::kPlaybackStateConfigKey)
            == attempts_before_missing);

    const int clear_calls_before_last =
        backend->ClearSourceCalls;
    CHECK(coordinator->RemoveTrackFromQueue(
        Playback::TrackId{3}));
    executor->RunAll();
    snapshot = coordinator->Snapshot();
    CHECK(snapshot->TrackCount() == 0);
    CHECK(!snapshot->current_track.has_value());
    CHECK(!snapshot->is_playing);
    CHECK(!snapshot->is_busy);
    CHECK(backend->ClearSourceCalls
            == clear_calls_before_last + 1);
    written = ReadPlayback(store);
    CHECK(!written.current_track_id.has_value());
    CHECK(Near(written.position_seconds, 0.0));
    CHECK(backend->PlayCalls == 0);

    coordinator->SetQueue({tracks[0], tracks[1]});
    executor->RunAll();
    auto selection = coordinator->SelectTrack(tracks[1], false);
    executor->RunAll();
    CHECK(selection.get()
            == Playback::PlaybackSelectionResult::LoadStarted);
    backend->Duration = DurationFromSeconds(60.0);
    backend->RaiseMediaOpened();
    executor->RunAll();
    clock->Advance(std::chrono::seconds{5});
    backend->RaisePosition(DurationFromSeconds(8.0));
    executor->RunAll();
    CHECK(Near(ReadPlayback(store).position_seconds, 8.0));
    CHECK(backend->PlayCalls == 0);

    store.FailWrites.insert(Key(AppCore::kPlaybackStateConfigKey));
    coordinator->ClearQueue();
    executor->RunAll();
    snapshot = coordinator->Snapshot();
    CHECK(snapshot->TrackCount() == 0);
    CHECK(!snapshot->current_track.has_value());
    CHECK(Near(ReadPlayback(store).position_seconds, 8.0));
    CHECK(ReadPlayback(store).current_track_id
            == std::optional<Playback::TrackId>{
                Playback::TrackId{2}});
    CHECK(!saves.empty());
    if (!saves.empty()) {
        CHECK(!saves.back().IsSuccess());
        CHECK(saves.back().scope
                == AppCore::SaveScope::PlaybackState);
        CHECK(saves.back().ShouldNotify());
    }

    store.FailWrites.erase(Key(AppCore::kPlaybackStateConfigKey));
    CHECK(coordinator->SavePlaybackState().IsSuccess());
    written = ReadPlayback(store);
    CHECK(!written.current_track_id.has_value());
    CHECK(Near(written.position_seconds, 0.0));

    coordinator->SetQueue({tracks[0]});
    executor->RunAll();
    selection = coordinator->SelectTrack(tracks[0], false);
    executor->RunAll();
    CHECK(selection.get()
            == Playback::PlaybackSelectionResult::LoadStarted);
    backend->Duration = DurationFromSeconds(60.0);
    backend->RaiseMediaOpened();
    executor->RunAll();
    clock->Advance(std::chrono::seconds{5});
    backend->RaisePosition(DurationFromSeconds(7.0));
    executor->RunAll();
    CHECK(Near(ReadPlayback(store).position_seconds, 7.0));

    const int playback_attempts_before_dispose =
        store.AttemptsFor(AppCore::kPlaybackStateConfigKey);
    const int preferences_attempts_before_dispose =
        store.AttemptsFor(AppCore::kAutoExecConfigKey);
    coordinator->Dispose();
    CHECK(store.AttemptsFor(AppCore::kPlaybackStateConfigKey)
            == playback_attempts_before_dispose + 1);
    CHECK(store.AttemptsFor(AppCore::kAutoExecConfigKey)
            == preferences_attempts_before_dispose + 1);
    CHECK(backend->DisposeCalls == 1);
    CHECK(coordinator->IsDisposed());
    CHECK(coordinator->Snapshot() == nullptr);
    written = ReadPlayback(store);
    CHECK(written.current_track_id
            == std::optional<Playback::TrackId>{
                Playback::TrackId{1}});
    CHECK(Near(written.position_seconds, 7.0));

    coordinator->Dispose();
    CHECK(backend->DisposeCalls == 1);
    CHECK(store.AttemptsFor(AppCore::kPlaybackStateConfigKey)
            == playback_attempts_before_dispose + 1);
    const auto disposed_save = coordinator->SavePlaybackState();
    CHECK(!disposed_save.IsSuccess());
    CHECK(disposed_save.error.code
            == Runtime::ErrorCode::Unavailable);
    coordinator->ClearQueue();
    executor->RunAll();
    CHECK(store.AttemptsFor(AppCore::kPlaybackStateConfigKey)
            == playback_attempts_before_dispose + 1);

    {
        FailingConfigStore pending_store;
        SeedPreferences(pending_store);
        SeedPlayback(pending_store, std::nullopt, "0");
        AppCore::ConfigFacade pending_config(pending_store);
        auto pending_backend =
            std::make_shared<FakePlaybackBackend>();
        auto pending_executor =
            std::make_shared<ManualPlaybackExecutor>();
        auto pending_coordinator =
            std::make_unique<AppCore::PlaybackCoordinator>(
                pending_config,
                pending_backend,
                pending_executor,
                std::make_shared<ManualClock>());

        const std::vector<Playback::TrackData> pending_tracks{
            tracks[0]};
        static_cast<void>(
            pending_coordinator->Restore(pending_tracks));
        pending_coordinator->Dispose();
        CHECK(pending_coordinator->IsDisposed());
        CHECK(pending_backend->DisposeCalls == 1);
        pending_executor->RunAll();
        CHECK(pending_executor->PendingCount() == 0);
        CHECK(pending_backend->DisposeCalls == 1);
        CHECK(pending_backend->PlayCalls == 0);
        CHECK(pending_coordinator->Snapshot() == nullptr);
    }
}

} // namespace

std::pair<int, int> RunPlaybackCoordinatorTests() {
    TestStartupRestoreAndPreferences();
    TestPreferencePersistenceAndFailureRetention();
    TestThrottlesAndImmediateSaves();
    TestAsyncSelectionRaceAndFailureRetry();
    TestSaveFailureStreaksAndRetry();
    TestRemoveClearAndDispose();
    return {_checks, _failures};
}
