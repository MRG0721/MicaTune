// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "micatune/appcore/config_mappers.h"

#include "mapping_utils.h"
#include "micatune/appcore/models.h"

#include <cmath>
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

bool ParseRepeatMode(
    std::string_view value,
    playback::RepeatMode& mode) noexcept {
    if (detail::EqualsAsciiIgnoreCase(value, "all")) {
        mode = playback::RepeatMode::All;
        return true;
    }
    if (detail::EqualsAsciiIgnoreCase(value, "one")) {
        mode = playback::RepeatMode::One;
        return true;
    }
    if (detail::EqualsAsciiIgnoreCase(value, "off")) {
        mode = playback::RepeatMode::Off;
        return true;
    }
    return false;
}

bool ParseThemeMode(
    std::string_view value,
    AppThemeMode& mode) noexcept {
    if (detail::EqualsAsciiIgnoreCase(value, "system")) {
        mode = AppThemeMode::System;
        return true;
    }
    if (detail::EqualsAsciiIgnoreCase(value, "light")) {
        mode = AppThemeMode::Light;
        return true;
    }
    if (detail::EqualsAsciiIgnoreCase(value, "dark")) {
        mode = AppThemeMode::Dark;
        return true;
    }
    return false;
}

bool ParseBoolean(
    std::string_view value,
    bool& result) noexcept {
    value = detail::TrimAsciiWhitespace(value);
    if (detail::EqualsAsciiIgnoreCase(value, "true")) {
        result = true;
        return true;
    }
    if (detail::EqualsAsciiIgnoreCase(value, "false")) {
        result = false;
        return true;
    }
    return false;
}

runtime::Result<AppPreferences> MapDocument(
    const cfg::ConfigDocument& document) {
    if (document.version != kAutoExecSchemaVersion) {
        return runtime::Result<AppPreferences>::Failure(
            runtime::ErrorCode::Validation,
            "Unsupported autoexec schema version "
                + std::to_string(document.version) + ".");
    }

    AppPreferences preferences;
    for (const auto& command : document.commands) {
        const auto name = detail::AsciiLower(command.name);
        std::string_view value;
        runtime::Error argument_error;

        if (name == "repeat_mode") {
            if (!RequireSingleArgument(command, value, argument_error)) {
                return runtime::Result<AppPreferences>::Failure(
                    std::move(argument_error));
            }
            if (!ParseRepeatMode(value, preferences.repeat_mode)) {
                return runtime::Result<AppPreferences>::Failure(
                    runtime::ErrorCode::Validation,
                    "Invalid repeat_mode value '" + std::string(value)
                        + "'.");
            }
        } else if (name == "shuffle") {
            if (!RequireSingleArgument(command, value, argument_error)) {
                return runtime::Result<AppPreferences>::Failure(
                    std::move(argument_error));
            }
            if (!ParseBoolean(value, preferences.shuffle)) {
                return runtime::Result<AppPreferences>::Failure(
                    runtime::ErrorCode::Validation,
                    "Invalid boolean value '" + std::string(value)
                        + "' for 'shuffle'.");
            }
        } else if (name == "volume") {
            if (!RequireSingleArgument(command, value, argument_error)) {
                return runtime::Result<AppPreferences>::Failure(
                    std::move(argument_error));
            }
            if (!detail::ParseFiniteDouble(
                    value,
                    preferences.volume)) {
                return runtime::Result<AppPreferences>::Failure(
                    runtime::ErrorCode::Validation,
                    "Invalid finite number '" + std::string(value)
                        + "' for 'volume'.");
            }
        } else if (name == "muted") {
            if (!RequireSingleArgument(command, value, argument_error)) {
                return runtime::Result<AppPreferences>::Failure(
                    std::move(argument_error));
            }
            if (!ParseBoolean(value, preferences.is_muted)) {
                return runtime::Result<AppPreferences>::Failure(
                    runtime::ErrorCode::Validation,
                    "Invalid boolean value '" + std::string(value)
                        + "' for 'muted'.");
            }
        } else if (name == "volume_wheel_step_percent") {
            if (!RequireSingleArgument(command, value, argument_error)) {
                return runtime::Result<AppPreferences>::Failure(
                    std::move(argument_error));
            }
            if (!detail::ParseFiniteDouble(
                    value,
                    preferences.volume_wheel_step_percent)) {
                return runtime::Result<AppPreferences>::Failure(
                    runtime::ErrorCode::Validation,
                    "Invalid finite number '" + std::string(value)
                        + "' for 'volume_wheel_step_percent'.");
            }
        } else if (name == "theme_mode") {
            if (!RequireSingleArgument(command, value, argument_error)) {
                return runtime::Result<AppPreferences>::Failure(
                    std::move(argument_error));
            }
            if (!ParseThemeMode(value, preferences.theme_mode)) {
                return runtime::Result<AppPreferences>::Failure(
                    runtime::ErrorCode::Validation,
                    "Invalid theme_mode value '" + std::string(value)
                        + "'.");
            }
        } else if (name == "transparency") {
            if (!RequireSingleArgument(command, value, argument_error)) {
                return runtime::Result<AppPreferences>::Failure(
                    std::move(argument_error));
            }
            if (!ParseBoolean(
                    value,
                    preferences.transparency_enabled)) {
                return runtime::Result<AppPreferences>::Failure(
                    runtime::ErrorCode::Validation,
                    "Invalid boolean value '" + std::string(value)
                        + "' for 'transparency'.");
            }
        } else if (name == "accent_color") {
            if (!RequireSingleArgument(command, value, argument_error)) {
                return runtime::Result<AppPreferences>::Failure(
                    std::move(argument_error));
            }

            preferences.accent_color_hex = value.empty()
                ? std::nullopt
                : detail::NormalizeHex(value);
        }
    }

    return runtime::Result<AppPreferences>::Success(
        std::move(preferences));
}

playback::RepeatMode NormalizeRepeatMode(
    playback::RepeatMode mode) noexcept {
    switch (mode) {
    case playback::RepeatMode::All:
    case playback::RepeatMode::One:
    case playback::RepeatMode::Off:
        return mode;
    default:
        return playback::RepeatMode::All;
    }
}

AppThemeMode NormalizeThemeMode(AppThemeMode mode) noexcept {
    switch (mode) {
    case AppThemeMode::System:
    case AppThemeMode::Light:
    case AppThemeMode::Dark:
        return mode;
    default:
        return AppThemeMode::System;
    }
}

std::string_view RepeatModeName(
    playback::RepeatMode mode) noexcept {
    switch (mode) {
    case playback::RepeatMode::One:
        return "One";
    case playback::RepeatMode::Off:
        return "Off";
    default:
        return "All";
    }
}

std::string_view ThemeModeName(AppThemeMode mode) noexcept {
    switch (mode) {
    case AppThemeMode::Light:
        return "Light";
    case AppThemeMode::Dark:
        return "Dark";
    default:
        return "System";
    }
}

} // namespace

runtime::Result<AppPreferences> ParseAutoExecConfig(
    std::string_view text) {
    auto parsed = cfg::Parse(text);
    if (!parsed.Ok()) {
        return runtime::Result<AppPreferences>::Failure(
            runtime::ErrorCode::Parse,
            detail::DescribeDiagnostics(parsed.diagnostics));
    }

    return MapDocument(parsed.document);
}

runtime::Result<std::string> SerializeAutoExecConfig(
    const AppPreferences& preferences) {
    const auto repeat_mode =
        NormalizeRepeatMode(preferences.repeat_mode);
    const auto theme_mode =
        NormalizeThemeMode(preferences.theme_mode);
    const auto volume = std::isfinite(preferences.volume)
        ? preferences.volume
        : kDefaultVolume;
    const auto wheel_step =
        std::isfinite(preferences.volume_wheel_step_percent)
            ? preferences.volume_wheel_step_percent
            : kDefaultVolumeWheelStepPercent;
    const auto accent_color = preferences.accent_color_hex.has_value()
        ? detail::NormalizeHex(
            std::string_view(*preferences.accent_color_hex))
        : std::optional<std::string>{};

    cfg::ConfigDocument document;
    document.version = kAutoExecSchemaVersion;
    AddCommand(
        document,
        "repeat_mode",
        std::string(RepeatModeName(repeat_mode)),
        false);
    AddCommand(
        document,
        "shuffle",
        preferences.shuffle ? "true" : "false",
        false);
    AddCommand(
        document,
        "volume",
        detail::FormatDouble(volume),
        false);
    AddCommand(
        document,
        "muted",
        preferences.is_muted ? "true" : "false",
        false);
    AddCommand(
        document,
        "volume_wheel_step_percent",
        detail::FormatDouble(wheel_step),
        false);
    AddCommand(
        document,
        "theme_mode",
        std::string(ThemeModeName(theme_mode)),
        false);
    AddCommand(
        document,
        "transparency",
        preferences.transparency_enabled ? "true" : "false",
        false);
    AddCommand(
        document,
        "accent_color",
        accent_color.value_or(""),
        !accent_color.has_value());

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
