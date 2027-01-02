// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

namespace MicaTune.Services;

internal static class PathContainment
{
    public static bool TryGetRelativePath(
        string rootPath,
        string fullPath,
        out string relativePath)
    {
        relativePath = string.Empty;
        if (string.IsNullOrWhiteSpace(rootPath)
            || string.IsNullOrWhiteSpace(fullPath))
        {
            return false;
        }

        try
        {
            var normalizedRoot = Path.TrimEndingDirectorySeparator(
                Path.GetFullPath(rootPath));
            var normalizedFullPath = Path.GetFullPath(fullPath);
            var candidate = Path.GetRelativePath(
                normalizedRoot,
                normalizedFullPath);
            if (candidate.Length == 0
                || candidate == "."
                || Path.IsPathRooted(candidate)
                || IsParentTraversal(candidate))
            {
                return false;
            }

            relativePath = candidate;
            return true;
        }
        catch
        {
            return false;
        }
    }

    private static bool IsParentTraversal(string relativePath)
    {
        var value = relativePath.AsSpan();
        if (value.SequenceEqual(".."))
        {
            return true;
        }

        return value.Length > 2
            && value[0] == '.'
            && value[1] == '.'
            && (value[2] == Path.DirectorySeparatorChar
                || value[2] == Path.AltDirectorySeparatorChar);
    }
}
