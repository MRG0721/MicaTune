// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Runtime.InteropServices;

namespace MicaTune.Services.Native;

internal static unsafe class ConfigNativeApi
{
    internal const uint AbiVersion = 1;
    private const string LibraryName = "MicaTune.Config.Native";

    [StructLayout(LayoutKind.Sequential)]
    internal struct MtConfigStatus
    {
        public uint StructSize;
        public uint AbiVersion;
        public int Code;
        public uint Reserved;
        public fixed byte Message[256];

        public string GetMessage()
        {
            fixed (byte* pointer = Message)
            {
                return Marshal.PtrToStringUTF8((IntPtr)pointer)
                    ?? string.Empty;
            }
        }
    }

    [StructLayout(LayoutKind.Sequential)]
    internal readonly struct MtConfigStringView
    {
        public readonly IntPtr Data;
        public readonly ulong Length;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal readonly struct MtConfigSourceSpan
    {
        public readonly ulong Offset;
        public readonly ulong Length;
        public readonly uint Line;
        public readonly uint Column;
        public readonly uint Reserved;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct MtConfigDiagnosticView
    {
        public int Code;
        public int Severity;
        public MtConfigSourceSpan Span;
        public MtConfigStringView Message;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct MtConfigCommandView
    {
        public MtConfigStringView Name;
        public MtConfigSourceSpan Span;
        public ulong ArgumentCount;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct MtConfigArgumentView
    {
        public MtConfigStringView Value;
        public MtConfigSourceSpan Span;
        public uint Quoted;
        public uint Reserved;
    }

    internal const int MtConfigOk = 0;

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern uint mt_config_abi_version();

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mt_config_parse_utf8(
        byte[] data,
        ulong size,
        out IntPtr outResult,
        out MtConfigStatus outStatus);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern void mt_config_parse_result_destroy(
        IntPtr result);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mt_config_parse_result_is_valid(
        IntPtr result);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern uint mt_config_parse_result_version(
        IntPtr result);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern ulong mt_config_parse_result_command_count(
        IntPtr result);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern ulong mt_config_parse_result_diagnostic_count(
        IntPtr result);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mt_config_parse_result_get_command(
        IntPtr result,
        ulong index,
        out MtConfigCommandView outCommand,
        out MtConfigStatus outStatus);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mt_config_parse_result_get_argument(
        IntPtr result,
        ulong commandIndex,
        ulong argumentIndex,
        out MtConfigArgumentView outArgument,
        out MtConfigStatus outStatus);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mt_config_parse_result_get_diagnostic(
        IntPtr result,
        ulong index,
        out MtConfigDiagnosticView outDiagnostic,
        out MtConfigStatus outStatus);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mt_config_document_create(
        uint version,
        out IntPtr outDocument,
        out MtConfigStatus outStatus);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern void mt_config_document_destroy(
        IntPtr document);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mt_config_document_add_command(
        IntPtr document,
        byte[] commandNameUtf8,
        ulong commandNameLength,
        out ulong outCommandIndex,
        out MtConfigStatus outStatus);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mt_config_document_add_argument(
        IntPtr document,
        ulong commandIndex,
        byte[] valueUtf8,
        ulong valueLength,
        uint quoted,
        out ulong outArgumentIndex,
        out MtConfigStatus outStatus);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mt_config_serialize_utf8(
        IntPtr document,
        out IntPtr outResult,
        out MtConfigStatus outStatus);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern void mt_config_serialize_result_destroy(
        IntPtr result);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mt_config_serialize_result_is_valid(
        IntPtr result);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern ulong mt_config_serialize_result_diagnostic_count(
        IntPtr result);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mt_config_serialize_result_get_text(
        IntPtr result,
        out MtConfigStringView outText,
        out MtConfigStatus outStatus);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mt_config_serialize_result_get_diagnostic(
        IntPtr result,
        ulong index,
        out MtConfigDiagnosticView outDiagnostic,
        out MtConfigStatus outStatus);
}
