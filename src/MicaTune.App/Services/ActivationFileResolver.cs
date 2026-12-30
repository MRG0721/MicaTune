// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using Microsoft.Windows.AppLifecycle;
using Windows.ApplicationModel.Activation;

namespace MicaTune.Services;

internal static class ActivationFileResolver
{
    public static string? TryGetFilePath(string? argumentText)
    {
        if (string.IsNullOrWhiteSpace(argumentText))
        {
            return null;
        }

        var trimmed = argumentText.Trim();
        var candidates = new List<string> { trimmed };
        if (trimmed.StartsWith('"'))
        {
            var closingQuote = trimmed.IndexOf('"', 1);
            if (closingQuote > 1)
            {
                candidates.Add(trimmed[1..closingQuote]);
            }
        }
        else
        {
            var separatorIndex = trimmed.IndexOfAny([' ', '\t']);
            if (separatorIndex > 0)
            {
                candidates.Add(trimmed[..separatorIndex]);
            }
        }

        foreach (var candidate in candidates)
        {
            var filePath = NormalizeSupportedFilePath(candidate);
            if (filePath is not null)
            {
                return filePath;
            }
        }

        return null;
    }

    public static string? TryGetFilePath(
        AppActivationArguments? activationArguments)
    {
        if (activationArguments is null)
        {
            return null;
        }

        return activationArguments.Kind switch
        {
            ExtendedActivationKind.Launch
                or ExtendedActivationKind.CommandLineLaunch
                or ExtendedActivationKind.File =>
                    TryGetFilePathFromActivationData(activationArguments.Data),
            _ => null
        };
    }

    public static string? TryGetFilePathFromCommandLine(
        IEnumerable<string> commandLineArguments)
    {
        foreach (var argument in commandLineArguments)
        {
            var filePath = NormalizeSupportedFilePath(argument);
            if (filePath is not null)
            {
                return filePath;
            }
        }

        return null;
    }

    private static string? TryGetFilePathFromActivationData(object? data)
    {
        return data switch
        {
            ILaunchActivatedEventArgs launch =>
                TryGetFilePath(launch.Arguments),
            ICommandLineActivatedEventArgs commandLine =>
                TryGetFilePath(commandLine.Operation?.Arguments),
            IFileActivatedEventArgs file =>
                TryGetFilePathFromStorageItems(file.Files),
            _ => null
        };
    }

    private static string? TryGetFilePathFromStorageItems(
        IEnumerable<Windows.Storage.IStorageItem>? items)
    {
        if (items is null)
        {
            return null;
        }

        foreach (var item in items)
        {
            var filePath = NormalizeSupportedFilePath(item.Path);
            if (filePath is not null)
            {
                return filePath;
            }
        }

        return null;
    }

    private static string? NormalizeSupportedFilePath(string? value)
    {
        if (string.IsNullOrWhiteSpace(value))
        {
            return null;
        }

        var candidate = value.Trim();
        if (candidate.Length >= 2
            && candidate[0] == '"'
            && candidate[^1] == '"')
        {
            candidate = candidate[1..^1];
        }

        try
        {
            var fullPath = Path.GetFullPath(candidate);
            if (!File.Exists(fullPath) || !IsSupportedFile(fullPath))
            {
                return null;
            }

            return fullPath;
        }
        catch
        {
            return null;
        }
    }

    private static bool IsSupportedFile(string path)
    {
        var extension = Path.GetExtension(path);
        return LibraryService.SupportedExtensions.Any(
            supported => string.Equals(
                supported,
                extension,
                StringComparison.OrdinalIgnoreCase));
    }
}
