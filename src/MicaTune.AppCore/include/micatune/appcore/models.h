// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "micatune/playback/types.h"

namespace micatune::appcore {

inline constexpr double kDefaultVolume = 0.8;
inline constexpr double kDefaultVolumeWheelStepPercent = 2.0;
inline constexpr double kMinimumVolumeWheelStepPercent = 0.0;
inline constexpr double kMaximumVolumeWheelStepPercent = 100.0;

enum class AppThemeMode {
    System,
    Light,
    Dark
};

struct AppPreferences {
    playback::RepeatMode repeat_mode = playback::RepeatMode::All;
    bool shuffle = false;
    double volume = kDefaultVolume;
    bool is_muted = false;
    double volume_wheel_step_percent = kDefaultVolumeWheelStepPercent;
    AppThemeMode theme_mode = AppThemeMode::System;
    bool transparency_enabled = true;
    std::optional<std::string> accent_color_hex;

    bool operator==(const AppPreferences&) const = default;
};

struct AppPlaybackState {
    std::optional<playback::TrackId> current_track_id;
    double position_seconds = 0.0;

    bool operator==(const AppPlaybackState&) const = default;
};

struct LibraryRoot {
    playback::RootId id;
    playback::FilePath path;

    bool operator==(const LibraryRoot&) const = default;
};

struct TrackEntry {
    playback::TrackId id;
    playback::RootId root_id;
    std::int32_t position = 0;
    playback::RelativePath relative_path;
    std::string title;

    bool operator==(const TrackEntry&) const = default;
};

struct LibraryState {
    std::vector<LibraryRoot> roots;
    std::vector<TrackEntry> tracks;

    bool operator==(const LibraryState&) const = default;
};

} // namespace micatune::appcore
