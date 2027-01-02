// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>

namespace micatune::playback {

using PlaybackDuration =
    std::chrono::duration<std::int64_t, std::ratio<1, 10'000'000>>;

inline constexpr PlaybackDuration zero_duration{0};

struct TrackData {
    std::string id;
    std::string root_id;
    std::string relative_path;
    std::string file_path;
    std::string title;
    std::string file_name;
    std::string extension;

    bool operator==(const TrackData&) const = default;
};

enum class RepeatMode {
    All,
    One,
    Off
};

enum class PlaybackBackendState {
    None,
    Paused,
    Playing
};

enum class PlaybackSelectionResult {
    NotInQueue,
    ReopenedSameTrack,
    LoadStarted,
    Superseded,
    LoadFailed
};

class IRandomSource {
public:
    virtual ~IRandomSource() = default;
    virtual std::size_t NextIndex(std::size_t upper_bound) = 0;
};

} // namespace micatune::playback
