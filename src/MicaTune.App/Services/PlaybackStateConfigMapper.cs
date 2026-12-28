// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Globalization;
using MicaTune.Models;

namespace MicaTune.Services;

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

                    if (trackId.Length == 0)
                    {
                        state.CurrentTrackId = null;
                        break;
                    }

                    if (!ulong.TryParse(
                        trackId,
                        NumberStyles.None,
                        CultureInfo.InvariantCulture,
                        out var parsedTrackId))
                    {
                        error = $"Invalid current_track_id value '{trackId}'.";
                        return false;
                    }

                    state.CurrentTrackId = parsedTrackId;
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
        AddCommand(
            document,
            "current_track_id",
            state.CurrentTrackId?.ToString(CultureInfo.InvariantCulture)
                ?? string.Empty,
            quoted: state.CurrentTrackId is null);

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
