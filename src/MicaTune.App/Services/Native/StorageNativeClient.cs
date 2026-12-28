// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

using System.Runtime.InteropServices;
using System.Text;

namespace MicaTune.Services.Native;

internal static class StorageNativeClient
{
    private static readonly Encoding _strictUtf8 = new UTF8Encoding(
        encoderShouldEmitUTF8Identifier: false,
        throwOnInvalidBytes: true);

    internal sealed record ReadOutcome(
        bool Success,
        byte[] Data,
        int Code,
        uint Win32Error,
        string Error);

    internal sealed record WriteOutcome(
        bool Success,
        int Code,
        uint Win32Error,
        string Error);

    public static ReadOutcome ReadAllBytes(string path)
    {
        try
        {
            if (!IsAbiCompatible())
            {
                return ReadFailure(
                    code: -1,
                    win32Error: 0,
                    error: "The native storage ABI version is not supported.");
            }

            var pathBytes = _strictUtf8.GetBytes(path);
            var callResult = StorageNativeApi.mt_storage_read_all_utf8(
                pathBytes,
                (ulong)pathBytes.Length,
                out var data,
                out var size,
                out var result);
            if (callResult != StorageNativeApi.MtStorageOk)
            {
                return ReadFailure(
                    callResult,
                    result.Win32Error,
                    FormatResult(callResult, result));
            }

            try
            {
                if (size == 0)
                {
                    return new ReadOutcome(
                        Success: true,
                        Data: [],
                        Code: 0,
                        Win32Error: 0,
                        Error: string.Empty);
                }

                if (size > int.MaxValue)
                {
                    return ReadFailure(
                        code: -1,
                        win32Error: 0,
                        error: "The file is too large for managed memory.");
                }

                var bytes = new byte[(int)size];
                Marshal.Copy(data, bytes, 0, bytes.Length);
                return new ReadOutcome(
                    Success: true,
                    Data: bytes,
                    Code: 0,
                    Win32Error: 0,
                    Error: string.Empty);
            }
            finally
            {
                if (data != IntPtr.Zero)
                {
                    StorageNativeApi.mt_storage_free(data);
                }
            }
        }
        catch (Exception exception)
        {
            return ReadFailure(
                code: -1,
                win32Error: 0,
                error: exception.Message);
        }
    }

    public static WriteOutcome WriteBytesAtomic(
        string path,
        byte[] data)
    {
        ArgumentNullException.ThrowIfNull(data);

        try
        {
            if (!IsAbiCompatible())
            {
                return WriteFailure(
                    code: -1,
                    win32Error: 0,
                    error: "The native storage ABI version is not supported.");
            }

            var pathBytes = _strictUtf8.GetBytes(path);
            var callResult = StorageNativeApi.mt_storage_write_atomic_utf8(
                pathBytes,
                (ulong)pathBytes.Length,
                data,
                (ulong)data.Length,
                out var result);
            if (callResult != StorageNativeApi.MtStorageOk)
            {
                return WriteFailure(
                    callResult,
                    result.Win32Error,
                    FormatResult(callResult, result));
            }

            return new WriteOutcome(
                Success: true,
                Code: 0,
                Win32Error: 0,
                Error: string.Empty);
        }
        catch (Exception exception)
        {
            return WriteFailure(
                code: -1,
                win32Error: 0,
                error: exception.Message);
        }
    }

    private static bool IsAbiCompatible()
    {
        return StorageNativeApi.mt_storage_abi_version()
            == StorageNativeApi.AbiVersion;
    }

    private static string FormatResult(
        int callResult,
        StorageNativeApi.MtStorageResult result)
    {
        var message = result.GetMessage();
        if (!string.IsNullOrWhiteSpace(message))
        {
            return message;
        }

        return result.Win32Error != 0
            ? $"Native storage operation failed with code {callResult} (Win32 {result.Win32Error})."
            : $"Native storage operation failed with code {callResult}.";
    }

    private static ReadOutcome ReadFailure(
        int code,
        uint win32Error,
        string error)
    {
        return new ReadOutcome(
            Success: false,
            Data: [],
            Code: code,
            Win32Error: win32Error,
            Error: error);
    }

    private static WriteOutcome WriteFailure(
        int code,
        uint win32Error,
        string error)
    {
        return new WriteOutcome(
            Success: false,
            Code: code,
            Win32Error: win32Error,
            Error: error);
    }
}
