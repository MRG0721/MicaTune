// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Runtime.InteropServices;

namespace MicaTune.Services.Native;

internal static unsafe class StorageNativeApi
{
    internal const uint AbiVersion = 1;
    internal const int MtStorageOk = 0;
    private const string LibraryName = "MicaTune.Storage.Native";

    [StructLayout(LayoutKind.Sequential)]
    internal struct MtStorageResult
    {
        public uint StructSize;
        public uint AbiVersion;
        public int Code;
        public uint Win32Error;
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

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern uint mt_storage_abi_version();

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mt_storage_read_all_utf8(
        byte[] pathUtf8,
        ulong pathLength,
        out IntPtr outData,
        out ulong outSize,
        out MtStorageResult outResult);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern void mt_storage_free(
        IntPtr buffer);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern int mt_storage_write_atomic_utf8(
        byte[] pathUtf8,
        ulong pathLength,
        byte[] data,
        ulong dataSize,
        out MtStorageResult outResult);
}
