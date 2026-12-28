// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using MPlayer.Models;

namespace MPlayer.Services;

internal static class LibraryConfigMapper
{
    public const uint SchemaVersion = 1;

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

        var rootIds = new HashSet<string>(StringComparer.Ordinal);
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

                    var rootId = command.Arguments[0].Value;
                    var rootPath = command.Arguments[1].Value;
                    if (rootId.Length == 0 || rootPath.Length == 0)
                    {
                        error = "A root command requires non-empty ID and path values.";
                        return false;
                    }

                    if (!rootIds.Add(rootId))
                    {
                        error = $"Duplicate root ID '{rootId}'.";
                        return false;
                    }

                    state.Roots.Add(new LibraryRoot
                    {
                        Id = rootId,
                        Path = rootPath
                    });
                    break;

                case "track":
                    if (command.Arguments.Count != 4)
                    {
                        error = "Command 'track' requires exactly four arguments.";
                        return false;
                    }

                    var trackId = command.Arguments[0].Value;
                    var trackRootId = command.Arguments[1].Value;
                    var relativePath = command.Arguments[2].Value;
                    var title = command.Arguments[3].Value;
                    if (trackId.Length == 0
                        || trackRootId.Length == 0
                        || relativePath.Length == 0)
                    {
                        error = "A track command requires non-empty ID, root ID, and relative path values.";
                        return false;
                    }

                    state.Tracks.Add(new TrackEntry
                    {
                        Id = trackId,
                        RootId = trackRootId,
                        RelativePath = relativePath,
                        Title = title
                    });
                    break;

                default:
                    break;
            }
        }

        return true;
    }

    public static ConfigDocument ToDocument(LibraryState state)
    {
        ArgumentNullException.ThrowIfNull(state);

        var document = new ConfigDocument(SchemaVersion);
        foreach (var root in state.Roots)
        {
            var command = new ConfigCommand("root");
            command.Arguments.Add(CreateIdentifierArgument(root.Id));
            command.Arguments.Add(new ConfigArgument(root.Path, quoted: true));
            document.Commands.Add(command);
        }

        foreach (var track in state.Tracks)
        {
            var command = new ConfigCommand("track");
            command.Arguments.Add(CreateIdentifierArgument(track.Id));
            command.Arguments.Add(CreateIdentifierArgument(track.RootId));
            command.Arguments.Add(new ConfigArgument(
                track.RelativePath,
                quoted: true));
            command.Arguments.Add(new ConfigArgument(
                track.Title,
                quoted: true));
            document.Commands.Add(command);
        }

        return document;
    }

    private static ConfigArgument CreateIdentifierArgument(string value)
    {
        return new ConfigArgument(
            value ?? string.Empty,
            quoted: !IsHexIdentifier(value));
    }

    private static bool IsHexIdentifier(string? value)
    {
        return !string.IsNullOrEmpty(value)
            && value.All(character =>
                (character >= '0' && character <= '9')
                || (character >= 'a' && character <= 'f')
                || (character >= 'A' && character <= 'F'));
    }
}
