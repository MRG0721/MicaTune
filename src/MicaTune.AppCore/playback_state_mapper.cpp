// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "micatune/appcore/config_mappers.h"

#include "mapping_utils.h"
#include "micatune/appcore/models.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

import micatune.config;

namespace micatune::appcore {

namespace {

namespace cfg = micatune::config;
namespace runtime = micatune::runtime;

void AddCommand(
    cfg::ConfigDocument& document,
    std::string_view name,
    std::string value,
    bool quoted) {
    cfg::Command command;
    command.name = std::string(name);

    cfg::CommandArgument argument;
    argument.value = std::move(value);
    argument.quoted = quoted;
    command.arguments.push_back(std::move(argument));
    document.commands.push_back(std::move(command));
}

bool RequireSingleArgument(
    const cfg::Command& command,
    std::string_view& value,
    runtime::Error& error) {
    if (command.arguments.size() != 1) {
        error = runtime::Error::Make(
            runtime::ErrorCode::Validation,
            "Command '" + command.name
                + "' requires exactly one argument.");
        return false;
    }

    value = command.arguments.front().value;
    return true;
}

runtime::Result<AppPlaybackState> MapDocument(
    const cfg::ConfigDocument& document) {
    if (document.version != kPlaybackStateSchemaVersion) {
        return runtime::Result<AppPlaybackState>::Failure(
            runtime::ErrorCode::Validation,
            "Unsupported playback state schema version "
                + std::to_string(document.version) + ".");
    }

    AppPlaybackState state;
    for (const auto& command : document.commands) {
        const auto name = detail::AsciiLower(command.name);
        std::string_view value;
        runtime::Error argument_error;

        if (name == "current_track_id") {
            if (!RequireSingleArgument(command, value, argument_error)) {
                return runtime::Result<AppPlaybackState>::Failure(
                    std::move(argument_error));
            }

            if (value.empty()) {
                state.current_track_id.reset();
            } else {
                std::uint64_t track_id = 0;
                if (!detail::ParseUInt64(value, track_id)) {
                    return runtime::Result<AppPlaybackState>::Failure(
                        runtime::ErrorCode::Validation,
                        "Invalid current_track_id value '"
                            + std::string(value) + "'.");
                }
                state.current_track_id =
                    playback::TrackId{track_id};
            }
        } else if (name == "position_seconds") {
            if (!RequireSingleArgument(command, value, argument_error)) {
                return runtime::Result<AppPlaybackState>::Failure(
                    std::move(argument_error));
            }

            if (!detail::ParseFiniteDouble(
                    value,
                    state.position_seconds)) {
                return runtime::Result<AppPlaybackState>::Failure(
                    runtime::ErrorCode::Validation,
                    "Invalid position_seconds value '"
                        + std::string(value) + "'.");
            }
        }
    }

    return runtime::Result<AppPlaybackState>::Success(
        std::move(state));
}

} // namespace

runtime::Result<AppPlaybackState> ParsePlaybackStateConfig(
    std::string_view text) {
    auto parsed = cfg::Parse(text);
    if (!parsed.Ok()) {
        return runtime::Result<AppPlaybackState>::Failure(
            runtime::ErrorCode::Parse,
            detail::DescribeDiagnostics(parsed.diagnostics));
    }

    return MapDocument(parsed.document);
}

runtime::Result<std::string> SerializePlaybackStateConfig(
    const AppPlaybackState& state) {
    const auto position = std::isfinite(state.position_seconds)
        ? state.position_seconds
        : 0.0;

    cfg::ConfigDocument document;
    document.version = kPlaybackStateSchemaVersion;
    AddCommand(
        document,
        "current_track_id",
        state.current_track_id.has_value()
            ? std::to_string(state.current_track_id->value)
            : std::string{},
        !state.current_track_id.has_value());
    AddCommand(
        document,
        "position_seconds",
        detail::FormatDouble(position),
        false);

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
}

} // namespace micatune::appcore
