// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "micatune/appcore/appcore.h"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace AppCore = micatune::appcore;
namespace Playback = micatune::playback;
namespace Runtime = micatune::runtime;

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

#define CHECK(condition) Check((condition), #condition, __LINE__)

bool Near(double left, double right) {
    return std::abs(left - right) < 0.000001;
}

class MemoryConfigStore final : public AppCore::IConfigStore {
public:
    Runtime::Result<std::optional<std::string>> ReadAllBytes(
        std::string_view key) override {
        const std::string name(key);
        if (FailReads.contains(name)) {
            return Runtime::Result<std::optional<std::string>>::Failure(
                Runtime::ErrorCode::Io,
                "injected read failure");
        }

        const auto found = Files.find(name);
        if (found == Files.end()) {
            return Runtime::Result<std::optional<std::string>>::Success(
                std::nullopt);
        }

        return Runtime::Result<std::optional<std::string>>::Success(
            found->second);
    }

    Runtime::Result<void> WriteBytesAtomic(
        std::string_view key,
        std::string_view bytes) override {
        ++WriteAttempts;
        const std::string name(key);
        if (FailWrites.contains(name)) {
            return Runtime::Result<void>::Failure(
                Runtime::ErrorCode::Io,
                "injected write failure");
        }

        Files[name] = std::string(bytes);
        ++Writes;
        return Runtime::Result<void>::Success();
    }

    std::map<std::string, std::string> Files;
    std::set<std::string> FailReads;
    std::set<std::string> FailWrites;
    int Writes = 0;
    int WriteAttempts = 0;
};

constexpr std::string_view kLegacyAutoExecKey =
    "userdata/config/autoexec.json";
constexpr std::string_view kLegacyPlaybackKey =
    "cache/playback-states.json";
constexpr std::string_view kLegacyLibraryKey =
    "userdata/playlists/library.json";

constexpr std::string_view kDefaultAutoExecText =
    "version 1\n"
    "repeat_mode All\n"
    "shuffle false\n"
    "volume 0.8\n"
    "muted false\n"
    "volume_wheel_step_percent 2\n"
    "theme_mode System\n"
    "transparency true\n"
    "accent_color \"\"\n";

constexpr std::string_view kDefaultPlaybackText =
    "version 1\n"
    "current_track_id \"\"\n"
    "position_seconds 0\n";

constexpr std::string_view kDefaultLibraryText =
    "version 2\n";

void TestDefaultsAndLegacyJsonIgnored() {
    MemoryConfigStore store;
    const std::string legacy_autoexec =
        "{\"repeatMode\":\"One\",\"volume\":0.35}";
    const std::string legacy_playback =
        "{\"currentTrackId\":\"0123456789abcdef\"}";
    const std::string legacy_library = "{\"roots\":[],\"tracks\":[]}";
    store.Files[std::string(kLegacyAutoExecKey)] = legacy_autoexec;
    store.Files[std::string(kLegacyPlaybackKey)] = legacy_playback;
    store.Files[std::string(kLegacyLibraryKey)] = legacy_library;

    AppCore::ConfigFacade facade(store);

    const auto preferences = facade.LoadPreferences();
    CHECK(preferences.store_entry_missing);
    CHECK(preferences.loaded_from_store == false);
    CHECK(preferences.used_default);
    CHECK(preferences.default_written);
    CHECK(!preferences.error.has_value());
    CHECK(preferences.value == AppCore::AppPreferences{});
    CHECK(store.Files[std::string(AppCore::kAutoExecConfigKey)]
            == kDefaultAutoExecText);

    const auto playback = facade.LoadPlaybackState();
    CHECK(playback.store_entry_missing);
    CHECK(playback.loaded_from_store == false);
    CHECK(playback.used_default);
    CHECK(playback.default_written);
    CHECK(!playback.error.has_value());
    CHECK(playback.value == AppCore::AppPlaybackState{});
    CHECK(store.Files[std::string(AppCore::kPlaybackStateConfigKey)]
            == kDefaultPlaybackText);

    const auto library = facade.LoadLibrary();
    CHECK(library.store_entry_missing);
    CHECK(library.loaded_from_store == false);
    CHECK(library.used_default);
    CHECK(library.default_written);
    CHECK(!library.error.has_value());
    CHECK(library.value == AppCore::LibraryState{});
    CHECK(store.Files[std::string(AppCore::kLibraryConfigKey)]
            == kDefaultLibraryText);

    CHECK(store.Files[std::string(kLegacyAutoExecKey)] == legacy_autoexec);
    CHECK(store.Files[std::string(kLegacyPlaybackKey)] == legacy_playback);
    CHECK(store.Files[std::string(kLegacyLibraryKey)] == legacy_library);
}

void TestPreferencesCompatibility() {
    constexpr std::string_view source =
        "version 1\n"
        "repeat_mode one\n"
        "shuffle TRUE\n"
        "volume 0.35\n"
        "volume +0.42\n"
        "muted true\n"
        "volume_wheel_step_percent 5\n"
        "theme_mode dark\n"
        "transparency false\n"
        "accent_color 0078d4\n"
        "unknown_command ignored\n";

    auto parsed = AppCore::ParseAutoExecConfig(source);
    CHECK(parsed.IsOk());
    if (parsed.IsOk()) {
        const auto& preferences = parsed.Value();
        CHECK(preferences.repeat_mode == Playback::RepeatMode::One);
        CHECK(preferences.shuffle);
        CHECK(Near(preferences.volume, 0.42));
        CHECK(preferences.is_muted);
        CHECK(Near(preferences.volume_wheel_step_percent, 5.0));
        CHECK(preferences.theme_mode == AppCore::AppThemeMode::Dark);
        CHECK(!preferences.transparency_enabled);
        CHECK(preferences.accent_color_hex.has_value());
        CHECK(preferences.accent_color_hex
                == std::optional<std::string>{"#0078D4"});
    }

    auto serialized = AppCore::SerializeAutoExecConfig(
        parsed.IsOk() ? parsed.Value() : AppCore::AppPreferences{});
    CHECK(serialized.IsOk());
    if (serialized.IsOk()) {
        constexpr std::string_view expected =
            "version 1\n"
            "repeat_mode One\n"
            "shuffle true\n"
            "volume 0.42\n"
            "muted true\n"
            "volume_wheel_step_percent 5\n"
            "theme_mode Dark\n"
            "transparency false\n"
            "accent_color #0078D4\n";
        CHECK(serialized.Value() == expected);
    }

    const auto invalid_boolean = AppCore::ParseAutoExecConfig(
        "version 1\nshuffle maybe\n");
    CHECK(invalid_boolean.IsError());
    CHECK(invalid_boolean.GetError().code
            == Runtime::ErrorCode::Validation);

    const auto invalid_signed_number = AppCore::ParseAutoExecConfig(
        "version 1\nvolume +-1\n");
    CHECK(invalid_signed_number.IsError());

    const auto wrong_version = AppCore::ParseAutoExecConfig(
        "version 2\nshuffle true\n");
    CHECK(wrong_version.IsError());
    CHECK(wrong_version.GetError().code
            == Runtime::ErrorCode::Validation);

    const auto syntax_error = AppCore::ParseAutoExecConfig(
        "version 1\nshuffle\n");
    CHECK(syntax_error.IsError());
    CHECK(syntax_error.GetError().code == Runtime::ErrorCode::Parse);

    AppCore::AppPreferences normalized;
    normalized.volume = std::numeric_limits<double>::quiet_NaN();
    normalized.volume_wheel_step_percent =
        std::numeric_limits<double>::infinity();
    normalized.accent_color_hex = "not-a-color";
    const auto normalized_text =
        AppCore::SerializeAutoExecConfig(normalized);
    CHECK(normalized_text.IsOk());
    if (normalized_text.IsOk()) {
        CHECK(normalized_text.Value().find("volume 0.8\n")
                != std::string::npos);
        CHECK(normalized_text.Value().find(
                "volume_wheel_step_percent 2\n") != std::string::npos);
        CHECK(normalized_text.Value().find("accent_color \"\"\n")
                != std::string::npos);
    }

    AppCore::AppPreferences exponent;
    exponent.volume = 1.0e20;
    const auto exponent_text =
        AppCore::SerializeAutoExecConfig(exponent);
    CHECK(exponent_text.IsOk());
    if (exponent_text.IsOk()) {
        CHECK(exponent_text.Value().find("volume 1E+20\n")
                != std::string::npos);
    }

    const auto invalid_accent = AppCore::ParseAutoExecConfig(
        "version 1\naccent_color invalid\n");
    CHECK(invalid_accent.IsOk());
    if (invalid_accent.IsOk()) {
        CHECK(!invalid_accent.Value().accent_color_hex.has_value());
    }
}

void TestPlaybackStateCompatibility() {
    constexpr std::string_view source =
        "version 1\n"
        "current_track_id 18446744073709551615\n"
        "position_seconds 42.75\n";

    const auto parsed = AppCore::ParsePlaybackStateConfig(source);
    CHECK(parsed.IsOk());
    if (parsed.IsOk()) {
        CHECK(parsed.Value().current_track_id.has_value());
        CHECK(parsed.Value().current_track_id->value
                == std::numeric_limits<std::uint64_t>::max());
        CHECK(Near(parsed.Value().position_seconds, 42.75));
    }

    const auto serialized = AppCore::SerializePlaybackStateConfig(
        parsed.IsOk() ? parsed.Value() : AppCore::AppPlaybackState{});
    CHECK(serialized.IsOk());
    if (serialized.IsOk()) {
        CHECK(serialized.Value() == source);
    }

    const auto no_track = AppCore::ParsePlaybackStateConfig(
        "version 1\ncurrent_track_id \"\"\nposition_seconds 0\n");
    CHECK(no_track.IsOk());
    if (no_track.IsOk()) {
        CHECK(!no_track.Value().current_track_id.has_value());
        const auto text =
            AppCore::SerializePlaybackStateConfig(no_track.Value());
        CHECK(text.IsOk());
        CHECK(text.IsOk() && text.Value() == kDefaultPlaybackText);
    }

    const auto legacy_hex = AppCore::ParsePlaybackStateConfig(
        "version 1\ncurrent_track_id 0123456789abcdef\n");
    CHECK(legacy_hex.IsError());
    CHECK(legacy_hex.GetError().code
            == Runtime::ErrorCode::Validation);

    const auto overflow = AppCore::ParsePlaybackStateConfig(
        "version 1\ncurrent_track_id 18446744073709551616\n");
    CHECK(overflow.IsError());

    const auto non_finite = AppCore::ParsePlaybackStateConfig(
        "version 1\nposition_seconds nan\n");
    CHECK(non_finite.IsError());

    const auto unsupported_version =
        AppCore::ParsePlaybackStateConfig(
            "version 2\ncurrent_track_id 1\n");
    CHECK(unsupported_version.IsError());
    CHECK(unsupported_version.GetError().code
            == Runtime::ErrorCode::Validation);
}

void TestLibraryCompatibility() {
    constexpr std::string_view source =
        "version 2\n"
        "root 18446744073709551615 \"C:\\Music\\Root A\"\n"
        "track 9 18446744073709551615 1 \"B.wav\" \"B\"\n"
        "track 10 18446744073709551615 0 \"A.wav\" \"A\"\n"
        "ignored value\n";

    const auto parsed = AppCore::ParseLibraryConfig(source);
    CHECK(parsed.IsOk());
    if (parsed.IsOk()) {
        const auto& library = parsed.Value();
        CHECK(library.roots.size() == 1);
        CHECK(library.roots[0].id.value
                == std::numeric_limits<std::uint64_t>::max());
    }

    if (parsed.IsOk()) {
        const auto& library = parsed.Value();
        CHECK(library.tracks.size() == 2);
        CHECK(library.tracks[0].id.value == 10);
        CHECK(library.tracks[0].position == 0);
        CHECK(library.tracks[1].id.value == 9);
        CHECK(library.tracks[1].position == 1);
        CHECK(library.tracks[0].root_id.value
                == std::numeric_limits<std::uint64_t>::max());

        const auto serialized =
            AppCore::SerializeLibraryConfig(library);
        CHECK(serialized.IsOk());
        if (serialized.IsOk()) {
            constexpr std::string_view expected =
                "version 2\n"
                "root 18446744073709551615 \"C:\\Music\\Root A\"\n"
                "track 10 18446744073709551615 0 \"A.wav\" \"A\"\n"
                "track 9 18446744073709551615 1 \"B.wav\" \"B\"\n";
            CHECK(serialized.Value() == expected);
        }
    }

    constexpr std::string_view unicode_source =
        "version 2\n"
        "root 0 \"C:\\音乐\\专辑\"\n"
        "track 0 0 0 \"曲目\\歌.flac\" \"夜曲\"\n";
    const auto unicode = AppCore::ParseLibraryConfig(unicode_source);
    CHECK(unicode.IsOk());
    if (unicode.IsOk()) {
        const auto round_trip =
            AppCore::SerializeLibraryConfig(unicode.Value());
        CHECK(round_trip.IsOk());
        CHECK(round_trip.IsOk()
                && round_trip.Value() == unicode_source);
    }

    CHECK(AppCore::ParseLibraryConfig("version 1\n").IsError());
    CHECK(AppCore::ParseLibraryConfig(
        "version 2\nroot 0 \"A\"\nroot 0 \"B\"\n").IsError());
    CHECK(AppCore::ParseLibraryConfig(
        "version 2\n"
        "root 0 \"A\"\n"
        "track 0 0 0 \"A.wav\" \"A\"\n"
        "track 0 0 1 \"B.wav\" \"B\"\n").IsError());
    CHECK(AppCore::ParseLibraryConfig(
        "version 2\n"
        "track 0 4 0 \"A.wav\" \"A\"\n").IsError());
    CHECK(AppCore::ParseLibraryConfig(
        "version 2\n"
        "root 0 \"A\"\n"
        "track 0 0 0 \"A.wav\" \"A\"\n"
        "track 1 0 2 \"B.wav\" \"B\"\n").IsError());
    CHECK(AppCore::ParseLibraryConfig(
        "version 2\n"
        "root 0 \"A\"\n"
        "track 0 0 0 \"A.wav\" \"A\"\n"
        "track 1 0 0 \"B.wav\" \"B\"\n").IsError());
    CHECK(AppCore::ParseLibraryConfig(
        "version 2\nroot 18446744073709551616 \"A\"\n").IsError());
    CHECK(AppCore::ParseLibraryConfig(
        "version 2\nroot 0 \"\"\n").IsError());
    CHECK(AppCore::ParseLibraryConfig(
        "version 2\n"
        "root 0 \"A\"\n"
        "track 0 0 0 \"\" \"A\"\n").IsError());
    CHECK(AppCore::ParseLibraryConfig(
        "version 2\n"
        "root 0 \"A\"\n"
        "track 0 0 -1 \"A.wav\" \"A\"\n").IsError());
    CHECK(AppCore::ParseLibraryConfig(
        "version 2\nroot 0\n").IsError());
}

void TestFacadeTransactions() {
    MemoryConfigStore store;
    AppCore::ConfigFacade facade(store);

    AppCore::AppPreferences preferences;
    preferences.repeat_mode = Playback::RepeatMode::Off;
    preferences.shuffle = true;
    preferences.volume = 0.35;
    preferences.is_muted = true;
    preferences.volume_wheel_step_percent = 7;
    preferences.theme_mode = AppCore::AppThemeMode::Dark;
    preferences.transparency_enabled = false;
    preferences.accent_color_hex = "#0078d4";

    const auto saved = facade.SavePreferences(preferences);
    CHECK(saved.IsSuccess());
    CHECK(saved.scope == AppCore::SaveScope::Preferences);
    CHECK(store.WriteAttempts == 1);
    CHECK(store.Files[std::string(AppCore::kAutoExecConfigKey)]
            .find("accent_color #0078D4\n") != std::string::npos);

    const auto reloaded = facade.LoadPreferences();
    CHECK(!reloaded.store_entry_missing);
    CHECK(reloaded.loaded_from_store);
    CHECK(!reloaded.used_default);
    CHECK(reloaded.error == std::nullopt);
    CHECK(reloaded.value.repeat_mode == Playback::RepeatMode::Off);
    CHECK(reloaded.value.shuffle);
    CHECK(Near(reloaded.value.volume, 0.35));
    CHECK(reloaded.value.is_muted);
    CHECK(Near(reloaded.value.volume_wheel_step_percent, 7.0));
    CHECK(reloaded.value.theme_mode == AppCore::AppThemeMode::Dark);
    CHECK(!reloaded.value.transparency_enabled);
    CHECK(reloaded.value.accent_color_hex
            == std::optional<std::string>{"#0078D4"});

    const auto missing_failure_key = std::string(
        AppCore::kPlaybackStateConfigKey);
    store.FailWrites.insert(missing_failure_key);
    const auto missing_save_failure = facade.LoadPlaybackState();
    CHECK(missing_save_failure.used_default);
    CHECK(!missing_save_failure.default_written);
    CHECK(missing_save_failure.error.has_value());
    CHECK(missing_save_failure.error->code == Runtime::ErrorCode::Io);
    CHECK(!store.Files.contains(missing_failure_key));
    store.FailWrites.erase(missing_failure_key);

    const std::string original =
        "version 1\ncurrent_track_id 7\nposition_seconds 3.5\n";
    store.Files[missing_failure_key] = original;
    store.FailWrites.insert(missing_failure_key);
    AppCore::AppPlaybackState new_state;
    new_state.current_track_id = Playback::TrackId{9};
    new_state.position_seconds = 9.0;
    const auto write_failed = facade.SavePlaybackState(new_state);
    CHECK(!write_failed.IsSuccess());
    CHECK(write_failed.scope == AppCore::SaveScope::PlaybackState);
    CHECK(write_failed.error.code == Runtime::ErrorCode::Io);
    CHECK(store.Files[missing_failure_key] == original);
    store.FailWrites.erase(missing_failure_key);

    const auto playback_saved = facade.SavePlaybackState(new_state);
    CHECK(playback_saved.IsSuccess());
    CHECK(playback_saved.scope == AppCore::SaveScope::PlaybackState);
    CHECK(store.Files[missing_failure_key]
            == "version 1\n"
               "current_track_id 9\n"
               "position_seconds 9\n");
    const auto playback_reloaded = facade.LoadPlaybackState();
    CHECK(playback_reloaded.loaded_from_store);
    CHECK(playback_reloaded.value == new_state);

    const std::string corrupt_autoexec = "version 1\nshuffle\n";
    store.Files[std::string(AppCore::kAutoExecConfigKey)] =
        corrupt_autoexec;
    const auto corrupt = facade.LoadPreferences();
    CHECK(corrupt.used_default);
    CHECK(!corrupt.loaded_from_store);
    CHECK(!corrupt.default_written);
    CHECK(corrupt.error.has_value());
    CHECK(corrupt.error->code == Runtime::ErrorCode::Parse);
    CHECK(store.Files[std::string(AppCore::kAutoExecConfigKey)]
            == corrupt_autoexec);

    const std::string version_one_library =
        "version 1\n"
        "root a1b2c3d4 \"C:\\Music\"\n"
        "track 0123456789abcdef a1b2c3d4 \"Song.wav\" \"Song\"\n";
    store.Files[std::string(AppCore::kLibraryConfigKey)] =
        version_one_library;
    const auto unsupported = facade.LoadLibrary();
    CHECK(unsupported.used_default);
    CHECK(!unsupported.loaded_from_store);
    CHECK(!unsupported.default_written);
    CHECK(unsupported.error.has_value());
    CHECK(unsupported.error->code == Runtime::ErrorCode::Validation);
    CHECK(store.Files[std::string(AppCore::kLibraryConfigKey)]
            == version_one_library);

    AppCore::LibraryState invalid_library;
    invalid_library.roots.push_back(
        AppCore::LibraryRoot{Playback::RootId{0}, Playback::FilePath{"A"}});
    invalid_library.tracks.push_back(AppCore::TrackEntry{
        Playback::TrackId{0},
        Playback::RootId{0},
        0,
        Playback::RelativePath{"A.wav"},
        "A"});
    invalid_library.tracks.push_back(AppCore::TrackEntry{
        Playback::TrackId{1},
        Playback::RootId{0},
        0,
        Playback::RelativePath{"B.wav"},
        "B"});
    const auto invalid_save = facade.SaveLibrary(invalid_library);
    CHECK(!invalid_save.IsSuccess());
    CHECK(invalid_save.scope == AppCore::SaveScope::Library);
    CHECK(invalid_save.error.code == Runtime::ErrorCode::Validation);
    CHECK(store.Files[std::string(AppCore::kLibraryConfigKey)]
            == version_one_library);

    AppCore::LibraryState valid_library;
    valid_library.roots.push_back(AppCore::LibraryRoot{
        Playback::RootId{0},
        Playback::FilePath{"C:\\Music\\Root"}});
    valid_library.tracks.push_back(AppCore::TrackEntry{
        Playback::TrackId{8},
        Playback::RootId{0},
        1,
        Playback::RelativePath{"B.wav"},
        "B"});
    valid_library.tracks.push_back(AppCore::TrackEntry{
        Playback::TrackId{7},
        Playback::RootId{0},
        0,
        Playback::RelativePath{"A.wav"},
        "A"});
    const auto library_saved = facade.SaveLibrary(valid_library);
    CHECK(library_saved.IsSuccess());
    CHECK(library_saved.scope == AppCore::SaveScope::Library);
    CHECK(store.Files[std::string(AppCore::kLibraryConfigKey)]
            == "version 2\n"
               "root 0 \"C:\\Music\\Root\"\n"
               "track 7 0 0 \"A.wav\" \"A\"\n"
               "track 8 0 1 \"B.wav\" \"B\"\n");
    const auto library_reloaded = facade.LoadLibrary();
    CHECK(library_reloaded.loaded_from_store);
    CHECK(library_reloaded.value.tracks.size() == 2);
    if (library_reloaded.value.tracks.size() == 2) {
        CHECK(library_reloaded.value.tracks[0].id.value == 7);
        CHECK(library_reloaded.value.tracks[1].id.value == 8);
    }

    const auto read_failure_key = std::string(
        AppCore::kAutoExecConfigKey);
    store.FailReads.insert(read_failure_key);
    const auto read_failure = facade.LoadPreferences();
    CHECK(read_failure.used_default);
    CHECK(read_failure.error.has_value());
    CHECK(read_failure.error->code == Runtime::ErrorCode::Io);
    store.FailReads.erase(read_failure_key);

    const auto normalized_failure = AppCore::SaveResult::Failure(
        AppCore::SaveScope::Library,
        Runtime::Error{});
    CHECK(!normalized_failure.IsSuccess());
    CHECK(normalized_failure.error.code == Runtime::ErrorCode::Unknown);
}

} // namespace

std::pair<int, int> RunLibraryServiceTests();
std::pair<int, int> RunPlaybackCoordinatorTests();

int main() {
    TestDefaultsAndLegacyJsonIgnored();
    TestPreferencesCompatibility();
    TestPlaybackStateCompatibility();
    TestLibraryCompatibility();
    TestFacadeTransactions();
    const auto [library_checks, library_failures] =
        RunLibraryServiceTests();
    _checks += library_checks;
    _failures += library_failures;
    const auto [playback_checks, playback_failures] =
        RunPlaybackCoordinatorTests();
    _checks += playback_checks;
    _failures += playback_failures;

    if (_failures == 0) {
        std::cout << "PASS " << _checks << " checks\n";
        return 0;
    }

    std::cerr << "FAILED " << _failures << " of " << _checks << " checks\n";
    return 1;
}
