// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "micatune/appcore/config_mappers.h"

#include "mapping_utils.h"
#include "micatune/appcore/models.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

import micatune.config;

namespace micatune::appcore {

namespace {

namespace cfg = micatune::config;
namespace runtime = micatune::runtime;

void AddCommand(
    cfg::ConfigDocument& document,
    std::string_view name,
    std::vector<std::pair<std::string, bool>> arguments) {
    cfg::Command command;
    command.name = std::string(name);
    command.arguments.reserve(arguments.size());
    for (auto& [value, quoted] : arguments) {
        cfg::CommandArgument argument;
        argument.value = std::move(value);
        argument.quoted = quoted;
        command.arguments.push_back(std::move(argument));
    }
    document.commands.push_back(std::move(command));
}

runtime::Result<LibraryState> MapDocument(
    const cfg::ConfigDocument& document) {
    if (document.version != kLibrarySchemaVersion) {
        return runtime::Result<LibraryState>::Failure(
            runtime::ErrorCode::Validation,
            "Unsupported library schema version "
                + std::to_string(document.version) + ".");
    }

    std::vector<LibraryRoot> roots;
    std::vector<TrackEntry> tracks;
    std::unordered_set<playback::RootId> root_ids;
    std::unordered_set<playback::TrackId> track_ids;

    for (const auto& command : document.commands) {
        const auto name = detail::AsciiLower(command.name);
        if (name == "root") {
            if (command.arguments.size() != 2) {
                return runtime::Result<LibraryState>::Failure(
                    runtime::ErrorCode::Validation,
                    "Command 'root' requires exactly two arguments.");
            }

            std::uint64_t root_id = 0;
            if (!detail::ParseUInt64(
                    command.arguments[0].value,
                    root_id)) {
                return runtime::Result<LibraryState>::Failure(
                    runtime::ErrorCode::Validation,
                    "Invalid root ID '"
                        + command.arguments[0].value + "'.");
            }

            const auto& root_path = command.arguments[1].value;
            if (root_path.empty()) {
                return runtime::Result<LibraryState>::Failure(
                    runtime::ErrorCode::Validation,
                    "A root command requires a non-empty path value.");
            }

            const playback::RootId typed_root_id{root_id};
            if (!root_ids.insert(typed_root_id).second) {
                return runtime::Result<LibraryState>::Failure(
                    runtime::ErrorCode::Validation,
                    "Duplicate root ID '" + std::to_string(root_id)
                        + "'.");
            }

            playback::FilePath path;
            if (!detail::TryPathFromUtf8(root_path, path)) {
                return runtime::Result<LibraryState>::Failure(
                    runtime::ErrorCode::Validation,
                    "Invalid root path encoding.");
            }

            roots.push_back(LibraryRoot{
                typed_root_id,
                std::move(path)});
        } else if (name == "track") {
            if (command.arguments.size() != 5) {
                return runtime::Result<LibraryState>::Failure(
                    runtime::ErrorCode::Validation,
                    "Command 'track' requires exactly five arguments.");
            }

            std::uint64_t track_id = 0;
            if (!detail::ParseUInt64(
                    command.arguments[0].value,
                    track_id)) {
                return runtime::Result<LibraryState>::Failure(
                    runtime::ErrorCode::Validation,
                    "Invalid track ID '"
                        + command.arguments[0].value + "'.");
            }

            std::uint64_t root_id = 0;
            if (!detail::ParseUInt64(
                    command.arguments[1].value,
                    root_id)) {
                return runtime::Result<LibraryState>::Failure(
                    runtime::ErrorCode::Validation,
                    "Invalid track root ID '"
                        + command.arguments[1].value + "'.");
            }

            std::int32_t position = 0;
            if (!detail::ParseNonNegativeInt32(
                    command.arguments[2].value,
                    position)) {
                return runtime::Result<LibraryState>::Failure(
                    runtime::ErrorCode::Validation,
                    "Invalid track position '"
                        + command.arguments[2].value + "'.");
            }

            const auto& relative_path = command.arguments[3].value;
            if (relative_path.empty()) {
                return runtime::Result<LibraryState>::Failure(
                    runtime::ErrorCode::Validation,
                    "A track command requires a non-empty relative path value.");
            }

            const playback::TrackId typed_track_id{track_id};
            if (!track_ids.insert(typed_track_id).second) {
                return runtime::Result<LibraryState>::Failure(
                    runtime::ErrorCode::Validation,
                    "Duplicate track ID '" + std::to_string(track_id)
                        + "'.");
            }

            playback::RelativePath typed_relative_path;
            if (!detail::TryPathFromUtf8(
                    relative_path,
                    typed_relative_path)) {
                return runtime::Result<LibraryState>::Failure(
                    runtime::ErrorCode::Validation,
                    "Invalid track relative path encoding.");
            }

            tracks.push_back(TrackEntry{
                typed_track_id,
                playback::RootId{root_id},
                position,
                std::move(typed_relative_path),
                command.arguments[4].value});
        }
    }

    for (const auto& track : tracks) {
        if (!root_ids.contains(track.root_id)) {
            return runtime::Result<LibraryState>::Failure(
                runtime::ErrorCode::Validation,
                "Track ID '" + std::to_string(track.id.value)
                    + "' references missing root ID '"
                    + std::to_string(track.root_id.value) + "'.");
        }
    }

    std::stable_sort(
        tracks.begin(),
        tracks.end(),
        [](const TrackEntry& left, const TrackEntry& right) {
            return left.position < right.position;
        });

    for (std::size_t index = 0; index < tracks.size(); ++index) {
        if (index
                > static_cast<std::size_t>(
                    std::numeric_limits<std::int32_t>::max())
            || tracks[index].position
                != static_cast<std::int32_t>(index)) {
            return runtime::Result<LibraryState>::Failure(
                runtime::ErrorCode::Validation,
                "Track positions must form the continuous sequence 0..N-1.");
        }
    }

    return runtime::Result<LibraryState>::Success(
        LibraryState{
            std::move(roots),
            std::move(tracks)});
}

} // namespace

runtime::Result<LibraryState> ParseLibraryConfig(
    std::string_view text) {
    auto parsed = cfg::Parse(text);
    if (!parsed.Ok()) {
        return runtime::Result<LibraryState>::Failure(
            runtime::ErrorCode::Parse,
            detail::DescribeDiagnostics(parsed.diagnostics));
    }

    return MapDocument(parsed.document);
}

runtime::Result<std::string> SerializeLibraryConfig(
    const LibraryState& state) {
    try {
        cfg::ConfigDocument document;
        document.version = kLibrarySchemaVersion;

        for (const auto& root : state.roots) {
            AddCommand(
                document,
                "root",
                {
                    {std::to_string(root.id.value), false},
                    {detail::PathToUtf8(root.path), true}
                });
        }

        std::vector<const TrackEntry*> ordered_tracks;
        ordered_tracks.reserve(state.tracks.size());
        for (const auto& track : state.tracks) {
            ordered_tracks.push_back(&track);
        }
        std::stable_sort(
            ordered_tracks.begin(),
            ordered_tracks.end(),
            [](const TrackEntry* left, const TrackEntry* right) {
                return left->position < right->position;
            });

        for (const auto* track : ordered_tracks) {
            AddCommand(
                document,
                "track",
                {
                    {std::to_string(track->id.value), false},
                    {std::to_string(track->root_id.value), false},
                    {std::to_string(track->position), false},
                    {detail::PathToUtf8(track->relative_path), true},
                    {track->title, true}
                });
        }

        const auto validation = MapDocument(document);
        if (validation.IsError()) {
            return runtime::Result<std::string>::Failure(
                validation.GetError());
        }

        auto serialized = cfg::Serialize(document);
        if (!serialized.Ok()) {
            return runtime::Result<std::string>::Failure(
                runtime::ErrorCode::Parse,
                detail::DescribeDiagnostics(serialized.diagnostics));
        }

        return runtime::Result<std::string>::Success(
            std::move(serialized.text));
    } catch (...) {
        return runtime::Result<std::string>::Failure(
            runtime::ErrorCode::Validation,
            "Unable to encode library configuration.");
    }
}

} // namespace micatune::appcore
