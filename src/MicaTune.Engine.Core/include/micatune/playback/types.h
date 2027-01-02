// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <chrono>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>

namespace micatune::playback {

using PlaybackDuration =
    std::chrono::duration<std::int64_t, std::ratio<1, 10'000'000>>;

inline constexpr PlaybackDuration zero_duration{0};

struct TrackId {
    std::uint64_t value = 0;

    auto operator<=>(const TrackId&) const = default;
};

struct RootId {
    std::uint64_t value = 0;

    auto operator<=>(const RootId&) const = default;
};

using FilePath = std::filesystem::path;
using RelativePath = std::filesystem::path;

struct TrackData {
    TrackId id;
    RootId root_id;
    RelativePath relative_path;
    FilePath file_path;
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

namespace std {

template <>
struct hash<micatune::playback::TrackId> {
    size_t operator()(
        const micatune::playback::TrackId& id) const noexcept {
        return hash<std::uint64_t>{}(id.value);
    }
};

template <>
struct hash<micatune::playback::RootId> {
    size_t operator()(
        const micatune::playback::RootId& id) const noexcept {
        return hash<std::uint64_t>{}(id.value);
    }
};

} // namespace std
