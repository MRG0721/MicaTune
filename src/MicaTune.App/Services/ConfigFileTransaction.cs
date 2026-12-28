// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using MicaTune.Models;
using MicaTune.Services.Native;

namespace MicaTune.Services;

internal static class ConfigFileTransaction
{
    public static bool TryReadDocument(
        string path,
        out ConfigDocument document,
        out IReadOnlyList<ConfigDiagnostic> diagnostics,
        out string error)
    {
        document = new ConfigDocument();
        diagnostics = [];
        error = string.Empty;

        var readOutcome = StorageNativeClient.ReadAllBytes(path);
        if (!readOutcome.Success)
        {
            error = readOutcome.Error;
            return false;
        }

        var parseOutcome = ConfigNativeClient.Parse(readOutcome.Data);
        diagnostics = parseOutcome.Diagnostics;
        if (!parseOutcome.OperationalSuccess)
        {
            error = parseOutcome.Error;
            return false;
        }

        if (!parseOutcome.IsValid)
        {
            error = DescribeDiagnostics(parseOutcome.Diagnostics);
            return false;
        }

        document = parseOutcome.Document;
        return true;
    }

    public static bool TryWriteDocument(
        string path,
        ConfigDocument document,
        out string error)
    {
        ArgumentNullException.ThrowIfNull(document);
        error = string.Empty;

        var serializeOutcome = ConfigNativeClient.Serialize(document);
        if (!serializeOutcome.OperationalSuccess)
        {
            error = serializeOutcome.Error;
            return false;
        }

        if (!serializeOutcome.IsValid)
        {
            error = DescribeDiagnostics(serializeOutcome.Diagnostics);
            return false;
        }

        var roundTrip = ConfigNativeClient.Parse(serializeOutcome.Bytes);
        if (!roundTrip.OperationalSuccess || !roundTrip.IsValid)
        {
            error = roundTrip.OperationalSuccess
                ? $"Round-trip validation failed: {DescribeDiagnostics(roundTrip.Diagnostics)}"
                : $"Round-trip validation failed: {roundTrip.Error}";
            return false;
        }

        var writeOutcome = StorageNativeClient.WriteBytesAtomic(
            path,
            serializeOutcome.Bytes);
        if (!writeOutcome.Success)
        {
            error = writeOutcome.Error;
            return false;
        }

        return true;
    }

    public static string DescribeDiagnostics(
        IReadOnlyList<ConfigDiagnostic> diagnostics)
    {
        if (diagnostics.Count == 0)
        {
            return "Unknown configuration error.";
        }

        return string.Join(
            "; ",
            diagnostics.Select(diagnostic =>
                $"code {diagnostic.Code} at {diagnostic.Line}:{diagnostic.Column}: {diagnostic.Message}"));
    }
}
