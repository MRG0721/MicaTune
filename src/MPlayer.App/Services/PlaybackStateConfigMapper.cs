// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Globalization;
using MPlayer.Models;

namespace MPlayer.Services;

internal static class PlaybackStateConfigMapper
{
    public const uint SchemaVersion = 1;

    public static bool TryMap(
        ConfigDocument document,
        out AppPlaybackState state,
        out string error)
    {
        state = new AppPlaybackState();
        error = string.Empty;

        if (document.Version != SchemaVersion)
        {
            error = $"Unsupported playback state schema version {document.Version}.";
            return false;
        }

        foreach (var command in document.Commands)
        {
            switch (command.Name.ToLowerInvariant())
            {
                case "current_track_id":
                    if (!TryGetSingleArgument(command, out var trackId, out error))
                    {
                        return false;
                    }

                    state.CurrentTrackId = trackId.Length == 0
                        ? null
                        : trackId;
                    break;

                case "position_seconds":
                    if (!TryGetSingleArgument(command, out var positionText, out error))
                    {
                        return false;
                    }

                    if (!double.TryParse(
                        positionText,
                        NumberStyles.Float,
                        CultureInfo.InvariantCulture,
                        out var position)
                        || !double.IsFinite(position))
                    {
                        error = $"Invalid position_seconds value '{positionText}'.";
                        return false;
                    }

                    state.PositionSeconds = position;
                    break;

                default:
                    break;
            }
        }

        return true;
    }

    public static ConfigDocument ToDocument(AppPlaybackState state)
    {
        ArgumentNullException.ThrowIfNull(state);

        var document = new ConfigDocument(SchemaVersion);
        var trackId = state.CurrentTrackId;
        var trackIdIsBare = !string.IsNullOrEmpty(trackId)
            && IsHexIdentifier(trackId);
        AddCommand(
            document,
            "current_track_id",
            trackId ?? string.Empty,
            quoted: !trackIdIsBare);

        var position = double.IsFinite(state.PositionSeconds)
            ? state.PositionSeconds
            : 0;
        AddCommand(
            document,
            "position_seconds",
            FormatDouble(position),
            quoted: false);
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

    private static bool IsHexIdentifier(string value)
    {
        return value.Length > 0
            && value.All(character =>
                (character >= '0' && character <= '9')
                || (character >= 'a' && character <= 'f')
                || (character >= 'A' && character <= 'F'));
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
