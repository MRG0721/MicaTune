// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Runtime.InteropServices;
using System.Text;
using MicaTune.Models;

namespace MicaTune.Services.Native;

internal static class ConfigNativeClient
{
    private static readonly Encoding _utf8 = new UTF8Encoding(
        encoderShouldEmitUTF8Identifier: false,
        throwOnInvalidBytes: true);

    internal sealed record ParseOutcome(
        bool OperationalSuccess,
        bool IsValid,
        ConfigDocument Document,
        IReadOnlyList<ConfigDiagnostic> Diagnostics,
        string Error);

    internal sealed record SerializeOutcome(
        bool OperationalSuccess,
        bool IsValid,
        byte[] Bytes,
        IReadOnlyList<ConfigDiagnostic> Diagnostics,
        string Error);

    public static ParseOutcome Parse(byte[] bytes)
    {
        byte[] input = bytes ?? throw new ArgumentNullException(nameof(bytes));
        try
        {
            if (!IsAbiCompatible())
            {
                return ParseFailure("The native config ABI version is not supported.");
            }

            var callResult = ConfigNativeApi.mt_config_parse_utf8(
                input,
                (ulong)input.Length,
                out var result,
                out var status);
            if (callResult != ConfigNativeApi.MtConfigOk
                || result == IntPtr.Zero)
            {
                return ParseFailure(FormatStatus(callResult, status));
            }

            try
            {
                var isValid =
                    ConfigNativeApi.mt_config_parse_result_is_valid(result) != 0;
                var document = new ConfigDocument(
                    ConfigNativeApi.mt_config_parse_result_version(result));
                var commandCount =
                    ConfigNativeApi.mt_config_parse_result_command_count(result);

                for (ulong commandIndex = 0;
                    commandIndex < commandCount;
                    commandIndex++)
                {
                    var getCommandResult =
                        ConfigNativeApi.mt_config_parse_result_get_command(
                            result,
                            commandIndex,
                            out var commandView,
                            out status);
                    if (getCommandResult != ConfigNativeApi.MtConfigOk)
                    {
                        return ParseFailure(
                            FormatStatus(getCommandResult, status));
                    }

                    var command = new ConfigCommand(
                        ReadStringView(commandView.Name));
                    for (ulong argumentIndex = 0;
                        argumentIndex < commandView.ArgumentCount;
                        argumentIndex++)
                    {
                        var getArgumentResult =
                            ConfigNativeApi.mt_config_parse_result_get_argument(
                                result,
                                commandIndex,
                                argumentIndex,
                                out var argumentView,
                                out status);
                        if (getArgumentResult != ConfigNativeApi.MtConfigOk)
                        {
                            return ParseFailure(
                                FormatStatus(getArgumentResult, status));
                        }

                        command.Arguments.Add(new ConfigArgument(
                            ReadStringView(argumentView.Value),
                            argumentView.Quoted != 0));
                    }

                    document.Commands.Add(command);
                }

                var diagnostics = ReadParseDiagnostics(result);
                return new ParseOutcome(
                    OperationalSuccess: true,
                    IsValid: isValid,
                    Document: document,
                    Diagnostics: diagnostics,
                    Error: string.Empty);
            }
            finally
            {
                ConfigNativeApi.mt_config_parse_result_destroy(result);
            }
        }
        catch (Exception exception)
        {
            return ParseFailure(exception.Message);
        }
    }

    public static SerializeOutcome Serialize(ConfigDocument document)
    {
        ArgumentNullException.ThrowIfNull(document);

        try
        {
            if (!IsAbiCompatible())
            {
                return SerializeFailure(
                    "The native config ABI version is not supported.");
            }

            var createResult = ConfigNativeApi.mt_config_document_create(
                document.Version,
                out var nativeDocument,
                out var status);
            if (createResult != ConfigNativeApi.MtConfigOk
                || nativeDocument == IntPtr.Zero)
            {
                return SerializeFailure(FormatStatus(createResult, status));
            }

            try
            {
                foreach (var command in document.Commands)
                {
                    var commandBytes = _utf8.GetBytes(
                        command.Name ?? string.Empty);
                    var addCommandResult =
                        ConfigNativeApi.mt_config_document_add_command(
                            nativeDocument,
                            commandBytes,
                            (ulong)commandBytes.Length,
                            out var commandIndex,
                            out status);
                    if (addCommandResult != ConfigNativeApi.MtConfigOk)
                    {
                        return SerializeFailure(
                            FormatStatus(addCommandResult, status));
                    }

                    foreach (var argument in command.Arguments)
                    {
                        var argumentBytes = _utf8.GetBytes(
                            argument.Value ?? string.Empty);
                        var addArgumentResult =
                            ConfigNativeApi.mt_config_document_add_argument(
                                nativeDocument,
                                commandIndex,
                                argumentBytes,
                                (ulong)argumentBytes.Length,
                                argument.Quoted ? 1U : 0U,
                                out _,
                                out status);
                        if (addArgumentResult != ConfigNativeApi.MtConfigOk)
                        {
                            return SerializeFailure(
                                FormatStatus(addArgumentResult, status));
                        }
                    }
                }

                var serializeResult = ConfigNativeApi.mt_config_serialize_utf8(
                    nativeDocument,
                    out var nativeResult,
                    out status);
                if (serializeResult != ConfigNativeApi.MtConfigOk
                    || nativeResult == IntPtr.Zero)
                {
                    return SerializeFailure(
                        FormatStatus(serializeResult, status));
                }

                try
                {
                    var isValid =
                        ConfigNativeApi.mt_config_serialize_result_is_valid(
                            nativeResult) != 0;
                    var getTextResult =
                        ConfigNativeApi.mt_config_serialize_result_get_text(
                            nativeResult,
                            out var textView,
                            out status);
                    if (getTextResult != ConfigNativeApi.MtConfigOk)
                    {
                        return SerializeFailure(
                            FormatStatus(getTextResult, status));
                    }

                    var diagnostics =
                        ReadSerializeDiagnostics(nativeResult);
                    var bytes = ReadBytesView(textView);
                    return new SerializeOutcome(
                        OperationalSuccess: true,
                        IsValid: isValid,
                        Bytes: isValid ? bytes : [],
                        Diagnostics: diagnostics,
                        Error: string.Empty);
                }
                finally
                {
                    ConfigNativeApi.mt_config_serialize_result_destroy(
                        nativeResult);
                }
            }
            finally
            {
                ConfigNativeApi.mt_config_document_destroy(nativeDocument);
            }
        }
        catch (Exception exception)
        {
            return SerializeFailure(exception.Message);
        }
    }

    private static bool IsAbiCompatible()
    {
        return ConfigNativeApi.mt_config_abi_version()
            == ConfigNativeApi.AbiVersion;
    }

    private static List<ConfigDiagnostic> ReadParseDiagnostics(IntPtr result)
    {
        var count =
            ConfigNativeApi.mt_config_parse_result_diagnostic_count(result);
        var diagnostics = new List<ConfigDiagnostic>(
            checked((int)Math.Min(count, int.MaxValue)));

        for (ulong index = 0; index < count; index++)
        {
            var getResult =
                ConfigNativeApi.mt_config_parse_result_get_diagnostic(
                    result,
                    index,
                    out var view,
                    out var status);
            if (getResult != ConfigNativeApi.MtConfigOk)
            {
                throw new InvalidOperationException(
                    FormatStatus(getResult, status));
            }

            diagnostics.Add(ToDiagnostic(view));
        }

        return diagnostics;
    }

    private static List<ConfigDiagnostic> ReadSerializeDiagnostics(
        IntPtr result)
    {
        var count =
            ConfigNativeApi.mt_config_serialize_result_diagnostic_count(result);
        var diagnostics = new List<ConfigDiagnostic>(
            checked((int)Math.Min(count, int.MaxValue)));

        for (ulong index = 0; index < count; index++)
        {
            var getResult =
                ConfigNativeApi.mt_config_serialize_result_get_diagnostic(
                    result,
                    index,
                    out var view,
                    out var status);
            if (getResult != ConfigNativeApi.MtConfigOk)
            {
                throw new InvalidOperationException(
                    FormatStatus(getResult, status));
            }

            diagnostics.Add(ToDiagnostic(view));
        }

        return diagnostics;
    }

    private static ConfigDiagnostic ToDiagnostic(
        ConfigNativeApi.MtConfigDiagnosticView view)
    {
        return new ConfigDiagnostic(
            view.Code,
            view.Severity,
            view.Span.Offset,
            view.Span.Length,
            view.Span.Line,
            view.Span.Column,
            ReadStringView(view.Message));
    }

    private static string ReadStringView(
        ConfigNativeApi.MtConfigStringView view)
    {
        if (view.Length == 0)
        {
            return string.Empty;
        }

        if (view.Length > int.MaxValue)
        {
            throw new InvalidOperationException(
                "Native string view is too large for managed memory.");
        }

        var bytes = new byte[(int)view.Length];
        Marshal.Copy(view.Data, bytes, 0, bytes.Length);
        return Encoding.UTF8.GetString(bytes);
    }

    private static byte[] ReadBytesView(
        ConfigNativeApi.MtConfigStringView view)
    {
        if (view.Length == 0)
        {
            return [];
        }

        if (view.Length > int.MaxValue)
        {
            throw new InvalidOperationException(
                "Native text view is too large for managed memory.");
        }

        var bytes = new byte[(int)view.Length];
        Marshal.Copy(view.Data, bytes, 0, bytes.Length);
        return bytes;
    }

    private static string FormatStatus(
        int callResult,
        ConfigNativeApi.MtConfigStatus status)
    {
        var message = status.GetMessage();
        if (!string.IsNullOrWhiteSpace(message))
        {
            return message;
        }

        return $"Native config operation failed with code {callResult}.";
    }

    private static ParseOutcome ParseFailure(string error)
    {
        return new ParseOutcome(
            OperationalSuccess: false,
            IsValid: false,
            Document: new ConfigDocument(),
            Diagnostics: [],
            Error: error);
    }

    private static SerializeOutcome SerializeFailure(string error)
    {
        return new SerializeOutcome(
            OperationalSuccess: false,
            IsValid: false,
            Bytes: [],
            Diagnostics: [],
            Error: error);
    }
}
