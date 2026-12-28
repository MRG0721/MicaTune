// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Runtime.InteropServices;

namespace MPlayer.Services.Native;

internal static unsafe class ConfigNativeApi
{
    internal const uint AbiVersion = 1;
    private const string LibraryName = "MPlayer.Config.Native";

    [StructLayout(LayoutKind.Sequential)]
    internal struct MpConfigStatus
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
    internal readonly struct MpConfigStringView
    {
        public readonly IntPtr Data;
        public readonly ulong Length;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal readonly struct MpConfigSourceSpan
    {
        public readonly ulong Offset;
        public readonly ulong Length;
        public readonly uint Line;
        public readonly uint Column;
        public readonly uint Reserved;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct MpConfigDiagnosticView
    {
        public int Code;
        public int Severity;
        public MpConfigSourceSpan Span;
        public MpConfigStringView Message;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct MpConfigCommandView
    {
        public MpConfigStringView Name;
        public MpConfigSourceSpan Span;
        public ulong ArgumentCount;
    }

    [StructLayout(LayoutKind.Sequential)]
    internal struct MpConfigArgumentView
    {
        public MpConfigStringView Value;
        public MpConfigSourceSpan Span;
        public uint Quoted;
        public uint Reserved;
    }

    internal const int MpConfigOk = 0;

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern uint mp_config_abi_version();

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mp_config_parse_utf8(
        byte[] data,
        ulong size,
        out IntPtr outResult,
        out MpConfigStatus outStatus);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern void mp_config_parse_result_destroy(
        IntPtr result);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mp_config_parse_result_is_valid(
        IntPtr result);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern uint mp_config_parse_result_version(
        IntPtr result);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern ulong mp_config_parse_result_command_count(
        IntPtr result);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern ulong mp_config_parse_result_diagnostic_count(
        IntPtr result);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mp_config_parse_result_get_command(
        IntPtr result,
        ulong index,
        out MpConfigCommandView outCommand,
        out MpConfigStatus outStatus);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mp_config_parse_result_get_argument(
        IntPtr result,
        ulong commandIndex,
        ulong argumentIndex,
        out MpConfigArgumentView outArgument,
        out MpConfigStatus outStatus);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mp_config_parse_result_get_diagnostic(
        IntPtr result,
        ulong index,
        out MpConfigDiagnosticView outDiagnostic,
        out MpConfigStatus outStatus);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mp_config_document_create(
        uint version,
        out IntPtr outDocument,
        out MpConfigStatus outStatus);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern void mp_config_document_destroy(
        IntPtr document);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mp_config_document_add_command(
        IntPtr document,
        byte[] commandNameUtf8,
        ulong commandNameLength,
        out ulong outCommandIndex,
        out MpConfigStatus outStatus);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mp_config_document_add_argument(
        IntPtr document,
        ulong commandIndex,
        byte[] valueUtf8,
        ulong valueLength,
        uint quoted,
        out ulong outArgumentIndex,
        out MpConfigStatus outStatus);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mp_config_serialize_utf8(
        IntPtr document,
        out IntPtr outResult,
        out MpConfigStatus outStatus);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern void mp_config_serialize_result_destroy(
        IntPtr result);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mp_config_serialize_result_is_valid(
        IntPtr result);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern ulong mp_config_serialize_result_diagnostic_count(
        IntPtr result);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mp_config_serialize_result_get_text(
        IntPtr result,
        out MpConfigStringView outText,
        out MpConfigStatus outStatus);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mp_config_serialize_result_get_diagnostic(
        IntPtr result,
        ulong index,
        out MpConfigDiagnosticView outDiagnostic,
        out MpConfigStatus outStatus);
}
