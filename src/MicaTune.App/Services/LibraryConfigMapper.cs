// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Globalization;
using MicaTune.Models;

namespace MicaTune.Services;

internal static class LibraryConfigMapper
{
    public const uint SchemaVersion = 2;

    public static bool TryMap(
        ConfigDocument document,
        out LibraryState state,
        out string error)
    {
        state = new LibraryState();
        error = string.Empty;

        if (document.Version != SchemaVersion)
        {
            error = $"Unsupported library schema version {document.Version}.";
            return false;
        }

        var roots = new List<LibraryRoot>();
        var tracks = new List<TrackEntry>();
        var rootIds = new HashSet<ulong>();
        var trackIds = new HashSet<ulong>();

        foreach (var command in document.Commands)
        {
            switch (command.Name.ToLowerInvariant())
            {
                case "root":
                    if (command.Arguments.Count != 2)
                    {
                        error = "Command 'root' requires exactly two arguments.";
                        return false;
                    }

                    if (!TryParseId(command.Arguments[0].Value, out var rootId))
                    {
                        error = $"Invalid root ID '{command.Arguments[0].Value}'.";
                        return false;
                    }

                    var rootPath = command.Arguments[1].Value;
                    if (rootPath.Length == 0)
                    {
                        error = "A root command requires a non-empty path value.";
                        return false;
                    }

                    if (!rootIds.Add(rootId))
                    {
                        error = $"Duplicate root ID '{rootId}'.";
                        return false;
                    }

                    roots.Add(new LibraryRoot
                    {
                        Id = rootId,
                        Path = rootPath
                    });
                    break;

                case "track":
                    if (command.Arguments.Count != 5)
                    {
                        error = "Command 'track' requires exactly five arguments.";
                        return false;
                    }

                    if (!TryParseId(command.Arguments[0].Value, out var trackId))
                    {
                        error = $"Invalid track ID '{command.Arguments[0].Value}'.";
                        return false;
                    }

                    if (!TryParseId(command.Arguments[1].Value, out var trackRootId))
                    {
                        error = $"Invalid track root ID '{command.Arguments[1].Value}'.";
                        return false;
                    }

                    if (!int.TryParse(
                        command.Arguments[2].Value,
                        NumberStyles.None,
                        CultureInfo.InvariantCulture,
                        out var position))
                    {
                        error = $"Invalid track position '{command.Arguments[2].Value}'.";
                        return false;
                    }

                    var relativePath = command.Arguments[3].Value;
                    var title = command.Arguments[4].Value;
                    if (relativePath.Length == 0)
                    {
                        error = "A track command requires a non-empty relative path value.";
                        return false;
                    }

                    if (!trackIds.Add(trackId))
                    {
                        error = $"Duplicate track ID '{trackId}'.";
                        return false;
                    }

                    tracks.Add(new TrackEntry
                    {
                        Id = trackId,
                        RootId = trackRootId,
                        Position = position,
                        RelativePath = relativePath,
                        Title = title
                    });
                    break;

                default:
                    break;
            }
        }

        foreach (var track in tracks)
        {
            if (!rootIds.Contains(track.RootId))
            {
                error = $"Track ID '{track.Id}' references missing root ID '{track.RootId}'.";
                return false;
            }
        }

        var orderedTracks = tracks
            .OrderBy(track => track.Position)
            .ToArray();
        for (var index = 0; index < orderedTracks.Length; index++)
        {
            if (orderedTracks[index].Position != index)
            {
                error = "Track positions must form the continuous sequence 0..N-1.";
                return false;
            }
        }

        state.Roots = roots;
        state.Tracks = orderedTracks.ToList();
        return true;
    }

    public static bool TryToDocument(
        LibraryState state,
        out ConfigDocument document,
        out string error)
    {
        ArgumentNullException.ThrowIfNull(state);

        document = new ConfigDocument(SchemaVersion);
        error = string.Empty;
        if (state.Roots is null || state.Tracks is null)
        {
            error = "Library state roots and tracks must not be null.";
            return false;
        }

        foreach (var root in state.Roots)
        {
            var command = new ConfigCommand("root");
            command.Arguments.Add(CreateIdArgument(root.Id));
            command.Arguments.Add(new ConfigArgument(root.Path, quoted: true));
            document.Commands.Add(command);
        }

        foreach (var track in state.Tracks.OrderBy(track => track.Position))
        {
            var command = new ConfigCommand("track");
            command.Arguments.Add(CreateIdArgument(track.Id));
            command.Arguments.Add(CreateIdArgument(track.RootId));
            command.Arguments.Add(CreateNumberArgument(track.Position));
            command.Arguments.Add(new ConfigArgument(
                track.RelativePath,
                quoted: true));
            command.Arguments.Add(new ConfigArgument(
                track.Title,
                quoted: true));
            document.Commands.Add(command);
        }

        return TryMap(document, out _, out error);
    }

    private static bool TryParseId(string value, out ulong id)
    {
        return ulong.TryParse(
            value,
            NumberStyles.None,
            CultureInfo.InvariantCulture,
            out id);
    }

    private static ConfigArgument CreateIdArgument(ulong id)
    {
        return CreateNumberArgument(id);
    }

    private static ConfigArgument CreateNumberArgument<T>(T value)
        where T : IFormattable
    {
        return new ConfigArgument(
            value.ToString(null, CultureInfo.InvariantCulture),
            quoted: false);
    }
}
