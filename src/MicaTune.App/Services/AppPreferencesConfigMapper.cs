// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Globalization;
using MicaTune.Engine;
using MicaTune.Models;

namespace MicaTune.Services;

internal static class AppPreferencesConfigMapper
{
    public const uint SchemaVersion = 1;

    public static bool TryMap(
        ConfigDocument document,
        out AppPreferences preferences,
        out string error)
    {
        preferences = new AppPreferences();
        error = string.Empty;

        if (document.Version != SchemaVersion)
        {
            error = $"Unsupported autoexec schema version {document.Version}.";
            return false;
        }

        foreach (var command in document.Commands)
        {
            switch (command.Name.ToLowerInvariant())
            {
                case "repeat_mode":
                    if (!TryGetSingleArgument(command, out var repeatValue, out error)
                        || !TryParseRepeatMode(repeatValue, out var repeatMode))
                    {
                        error = string.IsNullOrEmpty(error)
                            ? $"Invalid repeat_mode value '{repeatValue}'."
                            : error;
                        return false;
                    }

                    preferences.RepeatMode = repeatMode;
                    break;

                case "shuffle":
                    if (!TryGetBoolean(command, out var shuffle, out error))
                    {
                        return false;
                    }

                    preferences.Shuffle = shuffle;
                    break;

                case "volume":
                    if (!TryGetDouble(command, out var volume, out error))
                    {
                        return false;
                    }

                    preferences.Volume = volume;
                    break;

                case "muted":
                    if (!TryGetBoolean(command, out var muted, out error))
                    {
                        return false;
                    }

                    preferences.IsMuted = muted;
                    break;

                case "volume_wheel_step_percent":
                    if (!TryGetDouble(command, out var wheelStep, out error))
                    {
                        return false;
                    }

                    preferences.VolumeWheelStepPercent = wheelStep;
                    break;

                case "theme_mode":
                    if (!TryGetSingleArgument(command, out var themeValue, out error)
                        || !TryParseThemeMode(themeValue, out var themeMode))
                    {
                        error = string.IsNullOrEmpty(error)
                            ? $"Invalid theme_mode value '{themeValue}'."
                            : error;
                        return false;
                    }

                    preferences.ThemeMode = themeMode;
                    break;

                case "transparency":
                    if (!TryGetBoolean(command, out var transparency, out error))
                    {
                        return false;
                    }

                    preferences.TransparencyEnabled = transparency;
                    break;

                case "accent_color":
                    if (!TryGetSingleArgument(command, out var accentValue, out error))
                    {
                        return false;
                    }

                    preferences.AccentColorHex = accentValue.Length == 0
                        ? null
                        : AccentColorPalette.NormalizeHex(accentValue);
                    break;

                default:
                    break;
            }
        }

        return true;
    }

    public static ConfigDocument ToDocument(AppPreferences preferences)
    {
        ArgumentNullException.ThrowIfNull(preferences);

        var defaults = new AppPreferences();
        var document = new ConfigDocument(SchemaVersion);
        var repeatMode = Enum.IsDefined(preferences.RepeatMode)
            ? preferences.RepeatMode
            : defaults.RepeatMode;
        var themeMode = Enum.IsDefined(preferences.ThemeMode)
            ? preferences.ThemeMode
            : defaults.ThemeMode;
        var volume = double.IsFinite(preferences.Volume)
            ? preferences.Volume
            : defaults.Volume;
        var wheelStep = double.IsFinite(preferences.VolumeWheelStepPercent)
            ? preferences.VolumeWheelStepPercent
            : defaults.VolumeWheelStepPercent;
        var accentColor = AccentColorPalette.NormalizeHex(
            preferences.AccentColorHex);

        AddCommand(document, "repeat_mode", repeatMode.ToString(), quoted: false);
        AddCommand(
            document,
            "shuffle",
            preferences.Shuffle ? "true" : "false",
            quoted: false);
        AddCommand(document, "volume", FormatDouble(volume), quoted: false);
        AddCommand(
            document,
            "muted",
            preferences.IsMuted ? "true" : "false",
            quoted: false);
        AddCommand(
            document,
            "volume_wheel_step_percent",
            FormatDouble(wheelStep),
            quoted: false);
        AddCommand(document, "theme_mode", themeMode.ToString(), quoted: false);
        AddCommand(
            document,
            "transparency",
            preferences.TransparencyEnabled ? "true" : "false",
            quoted: false);
        AddCommand(
            document,
            "accent_color",
            accentColor ?? string.Empty,
            quoted: accentColor is null);

        return document;
    }

    private static bool TryGetSingleArgument(
        ConfigCommand command,
        out string value,
        out string error)
    {
        value = string.Empty;
        error = string.Empty;
        if (command.Arguments.Count != 1)
        {
            error = $"Command '{command.Name}' requires exactly one argument.";
            return false;
        }

        value = command.Arguments[0].Value;
        return true;
    }

    private static bool TryGetBoolean(
        ConfigCommand command,
        out bool value,
        out string error)
    {
        value = false;
        if (!TryGetSingleArgument(command, out var text, out error))
        {
            return false;
        }

        if (!bool.TryParse(text, out value))
        {
            error = $"Invalid boolean value '{text}' for '{command.Name}'.";
            return false;
        }

        return true;
    }

    private static bool TryGetDouble(
        ConfigCommand command,
        out double value,
        out string error)
    {
        value = 0;
        if (!TryGetSingleArgument(command, out var text, out error))
        {
            return false;
        }

        if (!double.TryParse(
            text,
            NumberStyles.Float,
            CultureInfo.InvariantCulture,
            out value)
            || !double.IsFinite(value))
        {
            error = $"Invalid finite number '{text}' for '{command.Name}'.";
            return false;
        }

        return true;
    }

    private static bool TryParseRepeatMode(
        string value,
        out RepeatMode mode)
    {
        mode = value.ToLowerInvariant() switch
        {
            "all" => RepeatMode.All,
            "one" => RepeatMode.One,
            "off" => RepeatMode.Off,
            _ => RepeatMode.All
        };
        return value.Equals("all", StringComparison.OrdinalIgnoreCase)
            || value.Equals("one", StringComparison.OrdinalIgnoreCase)
            || value.Equals("off", StringComparison.OrdinalIgnoreCase);
    }

    private static bool TryParseThemeMode(
        string value,
        out AppThemeMode mode)
    {
        mode = value.ToLowerInvariant() switch
        {
            "system" => AppThemeMode.System,
            "light" => AppThemeMode.Light,
            "dark" => AppThemeMode.Dark,
            _ => AppThemeMode.System
        };
        return value.Equals("system", StringComparison.OrdinalIgnoreCase)
            || value.Equals("light", StringComparison.OrdinalIgnoreCase)
            || value.Equals("dark", StringComparison.OrdinalIgnoreCase);
    }

    private static string FormatDouble(double value)
    {
        if (value == 0)
        {
            return "0";
        }

        return value.ToString("R", CultureInfo.InvariantCulture);
    }

    private static void AddCommand(
        ConfigDocument document,
        string name,
        string value,
        bool quoted)
    {
        var command = new ConfigCommand(name);
        command.Arguments.Add(new ConfigArgument(value, quoted));
        document.Commands.Add(command);
    }
}
