// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>

#include "MicaTune.Storage.Native.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <limits>
#include <new>
#include <string>
#include <string_view>

namespace
{
    constexpr std::uint32_t kAbiVersion = 1;
    std::atomic<std::uint64_t> g_tempCounter{ 0 };

    void InitializeResult(MtStorageResult* result) noexcept
    {
        if (result == nullptr)
        {
            return;
        }

        std::memset(result, 0, sizeof(*result));
        result->struct_size = sizeof(*result);
        result->abi_version = kAbiVersion;
        result->code = MT_STORAGE_OK;
    }

    void SetResult(
        MtStorageResult* result,
        std::int32_t code,
        std::uint32_t win32Error,
        std::string_view message) noexcept
    {
        if (result == nullptr)
        {
            return;
        }

        InitializeResult(result);
        result->code = code;
        result->win32_error = win32Error;
        if (!message.empty())
        {
            const auto copyLength = std::min<std::size_t>(
                message.size(),
                sizeof(result->message) - 1);
            std::memcpy(result->message, message.data(), copyLength);
            result->message[copyLength] = '\0';
        }
    }

    bool ConvertUtf8Path(
        const std::uint8_t* pathUtf8,
        std::uint64_t pathLength,
        std::wstring& converted,
        std::int32_t& errorCode,
        std::uint32_t& win32Error)
    {
        if (pathUtf8 == nullptr || pathLength == 0)
        {
            errorCode = MT_STORAGE_INVALID_ARGUMENT;
            win32Error = 0;
            return false;
        }

        if (pathLength > static_cast<std::uint64_t>(
            std::numeric_limits<int>::max()))
        {
            errorCode = MT_STORAGE_PATH_TOO_LONG;
            win32Error = ERROR_FILENAME_EXCED_RANGE;
            return false;
        }

        const auto pathBytes = std::string_view(
            reinterpret_cast<const char*>(pathUtf8),
            static_cast<std::size_t>(pathLength));
        if (pathBytes.find('\0') != std::string_view::npos)
        {
            errorCode = MT_STORAGE_INVALID_ARGUMENT;
            win32Error = ERROR_INVALID_NAME;
            return false;
        }

        const auto utf8Length = static_cast<int>(pathLength);
        const auto requiredLength = MultiByteToWideChar(
            CP_UTF8,
            MB_ERR_INVALID_CHARS,
            pathBytes.data(),
            utf8Length,
            nullptr,
            0);
        if (requiredLength <= 0)
        {
            const auto nativeError = GetLastError();
            errorCode = nativeError == ERROR_NO_UNICODE_TRANSLATION
                ? MT_STORAGE_INVALID_UTF8_PATH
                : MT_STORAGE_INVALID_ARGUMENT;
            win32Error = nativeError;
            return false;
        }

        converted.resize(static_cast<std::size_t>(requiredLength));
        const auto writtenLength = MultiByteToWideChar(
            CP_UTF8,
            MB_ERR_INVALID_CHARS,
            pathBytes.data(),
            utf8Length,
            converted.data(),
            requiredLength);
        if (writtenLength != requiredLength)
        {
            const auto nativeError = GetLastError();
            errorCode = nativeError == ERROR_NO_UNICODE_TRANSLATION
                ? MT_STORAGE_INVALID_UTF8_PATH
                : MT_STORAGE_INVALID_ARGUMENT;
            win32Error = nativeError;
            return false;
        }

        return true;
    }

    bool ResolveFullPath(
        const std::wstring& path,
        std::wstring& fullPath,
        std::uint32_t& win32Error)
    {
        const auto required = GetFullPathNameW(
            path.c_str(),
            0,
            nullptr,
            nullptr);
        if (required == 0)
        {
            win32Error = GetLastError();
            return false;
        }

        fullPath.resize(required);
        const auto written = GetFullPathNameW(
            path.c_str(),
            required,
            fullPath.data(),
            nullptr);
        if (written == 0 || written >= required)
        {
            win32Error = written == 0 ? GetLastError() : ERROR_BUFFER_OVERFLOW;
            return false;
        }

        fullPath.resize(written);
        return true;
    }

    std::wstring MakeTemporaryPath(
        const std::filesystem::path& target,
        std::uint64_t sequence)
    {
        const auto name =
            L".micatune-storage-"
            + std::to_wstring(GetCurrentProcessId())
            + L"-"
            + std::to_wstring(GetTickCount64())
            + L"-"
            + std::to_wstring(sequence)
            + L".tmp";
        return (target.parent_path() / name).wstring();
    }

    std::int32_t ReadAllBytes(
        const std::uint8_t* pathUtf8,
        std::uint64_t pathLength,
        std::uint8_t** outData,
        std::uint64_t* outSize,
        MtStorageResult* outResult)
    {
        InitializeResult(outResult);

        if (outData == nullptr || outSize == nullptr)
        {
            SetResult(
                outResult,
                MT_STORAGE_INVALID_ARGUMENT,
                ERROR_INVALID_PARAMETER,
                "out_data and out_size are required.");
            return MT_STORAGE_INVALID_ARGUMENT;
        }

        *outData = nullptr;
        *outSize = 0;

        std::wstring convertedPath;
        std::int32_t pathError = MT_STORAGE_OK;
        std::uint32_t nativeError = 0;
        if (!ConvertUtf8Path(
            pathUtf8,
            pathLength,
            convertedPath,
            pathError,
            nativeError))
        {
            SetResult(
                outResult,
                pathError,
                nativeError,
                "The path is not valid UTF-8.");
            return pathError;
        }

        std::wstring fullPath;
        if (!ResolveFullPath(convertedPath, fullPath, nativeError))
        {
            SetResult(
                outResult,
                MT_STORAGE_OPEN_READ_FAILED,
                nativeError,
                "Unable to resolve the target path.");
            return MT_STORAGE_OPEN_READ_FAILED;
        }

        HANDLE file = CreateFileW(
            fullPath.c_str(),
            GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_DELETE,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
            nullptr);
        if (file == INVALID_HANDLE_VALUE)
        {
            nativeError = GetLastError();
            SetResult(
                outResult,
                MT_STORAGE_OPEN_READ_FAILED,
                nativeError,
                "Unable to open the file for reading.");
            return MT_STORAGE_OPEN_READ_FAILED;
        }

        LARGE_INTEGER fileSize{};
        if (!GetFileSizeEx(file, &fileSize) || fileSize.QuadPart < 0)
        {
            nativeError = GetLastError();
            CloseHandle(file);
            SetResult(
                outResult,
                MT_STORAGE_READ_FAILED,
                nativeError,
                "Unable to determine the file size.");
            return MT_STORAGE_READ_FAILED;
        }

        const auto byteSize = static_cast<std::uint64_t>(fileSize.QuadPart);
        if (byteSize > static_cast<std::uint64_t>(
            std::numeric_limits<std::size_t>::max()))
        {
            CloseHandle(file);
            SetResult(
                outResult,
                MT_STORAGE_FILE_TOO_LARGE,
                ERROR_FILE_TOO_LARGE,
                "The file is too large for the current process.");
            return MT_STORAGE_FILE_TOO_LARGE;
        }

        if (byteSize == 0)
        {
            if (!CloseHandle(file))
            {
                nativeError = GetLastError();
                SetResult(
                    outResult,
                    MT_STORAGE_CLOSE_FAILED,
                    nativeError,
                    "Unable to close the file.");
                return MT_STORAGE_CLOSE_FAILED;
            }

            return MT_STORAGE_OK;
        }

        auto* buffer = static_cast<std::uint8_t*>(
            std::malloc(static_cast<std::size_t>(byteSize)));
        if (buffer == nullptr)
        {
            CloseHandle(file);
            SetResult(
                outResult,
                MT_STORAGE_OUT_OF_MEMORY,
                ERROR_NOT_ENOUGH_MEMORY,
                "Unable to allocate memory for the file contents.");
            return MT_STORAGE_OUT_OF_MEMORY;
        }

        std::uint64_t remaining = byteSize;
        std::uint8_t* cursor = buffer;
        while (remaining > 0)
        {
            const auto chunk = static_cast<DWORD>(
                std::min<std::uint64_t>(
                    remaining,
                    std::numeric_limits<DWORD>::max()));
            DWORD bytesRead = 0;
            if (!ReadFile(file, cursor, chunk, &bytesRead, nullptr))
            {
                nativeError = GetLastError();
                std::free(buffer);
                CloseHandle(file);
                SetResult(
                    outResult,
                    MT_STORAGE_READ_FAILED,
                    nativeError,
                    "Unable to read the complete file.");
                return MT_STORAGE_READ_FAILED;
            }

            if (bytesRead == 0)
            {
                std::free(buffer);
                CloseHandle(file);
                SetResult(
                    outResult,
                    MT_STORAGE_READ_FAILED,
                    ERROR_HANDLE_EOF,
                    "The file ended before the expected size was read.");
                return MT_STORAGE_READ_FAILED;
            }

            remaining -= bytesRead;
            cursor += bytesRead;
        }

        if (!CloseHandle(file))
        {
            nativeError = GetLastError();
            std::free(buffer);
            SetResult(
                outResult,
                MT_STORAGE_CLOSE_FAILED,
                nativeError,
                "Unable to close the file after reading.");
            return MT_STORAGE_CLOSE_FAILED;
        }

        *outData = buffer;
        *outSize = byteSize;
        return MT_STORAGE_OK;
    }

    std::int32_t WriteBytesAtomic(
        const std::uint8_t* pathUtf8,
        std::uint64_t pathLength,
        const std::uint8_t* data,
        std::uint64_t dataSize,
        MtStorageResult* outResult)
    {
        InitializeResult(outResult);

        if ((data == nullptr && dataSize != 0)
            || dataSize > static_cast<std::uint64_t>(
                std::numeric_limits<std::size_t>::max()))
        {
            SetResult(
                outResult,
                MT_STORAGE_INVALID_ARGUMENT,
                ERROR_INVALID_PARAMETER,
                "The data pointer and size are inconsistent.");
            return MT_STORAGE_INVALID_ARGUMENT;
        }

        std::wstring convertedPath;
        std::int32_t pathError = MT_STORAGE_OK;
        std::uint32_t nativeError = 0;
        if (!ConvertUtf8Path(
            pathUtf8,
            pathLength,
            convertedPath,
            pathError,
            nativeError))
        {
            SetResult(
                outResult,
                pathError,
                nativeError,
                "The path is not valid UTF-8.");
            return pathError;
        }

        std::wstring fullPath;
        if (!ResolveFullPath(convertedPath, fullPath, nativeError))
        {
            SetResult(
                outResult,
                MT_STORAGE_CREATE_TEMP_FAILED,
                nativeError,
                "Unable to resolve the target path.");
            return MT_STORAGE_CREATE_TEMP_FAILED;
        }

        const std::filesystem::path target(fullPath);
        if (target.filename().empty() || target.parent_path().empty())
        {
            SetResult(
                outResult,
                MT_STORAGE_INVALID_ARGUMENT,
                ERROR_INVALID_NAME,
                "The target path must identify a file in a directory.");
            return MT_STORAGE_INVALID_ARGUMENT;
        }

        std::wstring temporaryPath;
        HANDLE temporaryFile = INVALID_HANDLE_VALUE;
        for (int attempt = 0; attempt < 32; ++attempt)
        {
            const auto sequence = g_tempCounter.fetch_add(1);
            temporaryPath = MakeTemporaryPath(target, sequence);
            temporaryFile = CreateFileW(
                temporaryPath.c_str(),
                GENERIC_WRITE,
                0,
                nullptr,
                CREATE_NEW,
                FILE_ATTRIBUTE_NORMAL,
                nullptr);
            if (temporaryFile != INVALID_HANDLE_VALUE)
            {
                break;
            }

            nativeError = GetLastError();
            if (nativeError != ERROR_FILE_EXISTS
                && nativeError != ERROR_ALREADY_EXISTS)
            {
                break;
            }
        }

        if (temporaryFile == INVALID_HANDLE_VALUE)
        {
            if (nativeError == 0)
            {
                nativeError = GetLastError();
            }

            SetResult(
                outResult,
                MT_STORAGE_CREATE_TEMP_FAILED,
                nativeError,
                "Unable to create a temporary file in the target directory.");
            return MT_STORAGE_CREATE_TEMP_FAILED;
        }

        std::int32_t transactionError = MT_STORAGE_OK;
        std::uint32_t transactionWin32Error = 0;
        std::string_view transactionMessage;

        std::uint64_t remaining = dataSize;
        const std::uint8_t* cursor = data;
        while (remaining > 0)
        {
            const auto chunk = static_cast<DWORD>(
                std::min<std::uint64_t>(
                    remaining,
                    std::numeric_limits<DWORD>::max()));
            DWORD bytesWritten = 0;
            if (!WriteFile(
                temporaryFile,
                cursor,
                chunk,
                &bytesWritten,
                nullptr))
            {
                transactionError = MT_STORAGE_WRITE_FAILED;
                transactionWin32Error = GetLastError();
                transactionMessage = "Unable to write the complete temporary file.";
                break;
            }

            if (bytesWritten == 0)
            {
                transactionError = MT_STORAGE_WRITE_FAILED;
                transactionWin32Error = ERROR_WRITE_FAULT;
                transactionMessage = "The temporary file write made no progress.";
                break;
            }

            remaining -= bytesWritten;
            cursor += bytesWritten;
        }

        if (transactionError == MT_STORAGE_OK
            && !FlushFileBuffers(temporaryFile))
        {
            transactionError = MT_STORAGE_FLUSH_FAILED;
            transactionWin32Error = GetLastError();
            transactionMessage = "Unable to flush the temporary file to disk.";
        }

        if (!CloseHandle(temporaryFile)
            && transactionError == MT_STORAGE_OK)
        {
            transactionError = MT_STORAGE_CLOSE_FAILED;
            transactionWin32Error = GetLastError();
            transactionMessage = "Unable to close the temporary file.";
        }
        temporaryFile = INVALID_HANDLE_VALUE;

        if (transactionError == MT_STORAGE_OK)
        {
            const auto attributes = GetFileAttributesW(target.c_str());
            const auto targetExists = attributes != INVALID_FILE_ATTRIBUTES;
            if (!targetExists)
            {
                const auto attributesError = GetLastError();
                if (attributesError != ERROR_FILE_NOT_FOUND
                    && attributesError != ERROR_PATH_NOT_FOUND)
                {
                    transactionError = MT_STORAGE_REPLACE_FAILED;
                    transactionWin32Error = attributesError;
                    transactionMessage = "Unable to inspect the target path before replacement.";
                }
                else if (!MoveFileExW(
                    temporaryPath.c_str(),
                    target.c_str(),
                    MOVEFILE_WRITE_THROUGH))
                {
                    transactionError = MT_STORAGE_REPLACE_FAILED;
                    transactionWin32Error = GetLastError();
                    transactionMessage = "Unable to atomically move the temporary file into place.";
                }
            }
            else if (!ReplaceFileW(
                target.c_str(),
                temporaryPath.c_str(),
                nullptr,
                REPLACEFILE_WRITE_THROUGH,
                nullptr,
                nullptr))
            {
                transactionWin32Error = GetLastError();
                transactionError = MT_STORAGE_REPLACE_FAILED;
                transactionMessage = "Unable to atomically replace the target file.";
            }
        }

        if (transactionError != MT_STORAGE_OK)
        {
            const auto cleanupSucceeded =
                DeleteFileW(temporaryPath.c_str()) != FALSE;
            if (!cleanupSucceeded && GetLastError() != ERROR_FILE_NOT_FOUND)
            {
                SetResult(
                    outResult,
                    transactionError,
                    transactionWin32Error,
                    "The transaction failed and temporary file cleanup also failed.");
                return transactionError;
            }

            SetResult(
                outResult,
                transactionError,
                transactionWin32Error,
                transactionMessage);
            return transactionError;
        }

        return MT_STORAGE_OK;
    }
}

extern "C"
{
    std::uint32_t mt_storage_abi_version(void)
    {
        return kAbiVersion;
    }

    std::int32_t mt_storage_read_all_utf8(
        const std::uint8_t* path_utf8,
        std::uint64_t path_length,
        std::uint8_t** out_data,
        std::uint64_t* out_size,
        MtStorageResult* out_result)
    {
        try
        {
            return ReadAllBytes(
                path_utf8,
                path_length,
                out_data,
                out_size,
                out_result);
        }
        catch (const std::bad_alloc&)
        {
            SetResult(
                out_result,
                MT_STORAGE_OUT_OF_MEMORY,
                ERROR_NOT_ENOUGH_MEMORY,
                "Unable to allocate memory for the storage operation.");
            return MT_STORAGE_OUT_OF_MEMORY;
        }
        catch (...)
        {
            SetResult(
                out_result,
                MT_STORAGE_UNEXPECTED,
                0,
                "Unexpected native storage error while reading.");
            return MT_STORAGE_UNEXPECTED;
        }
    }

    void mt_storage_free(void* buffer)
    {
        std::free(buffer);
    }

    std::int32_t mt_storage_write_atomic_utf8(
        const std::uint8_t* path_utf8,
        std::uint64_t path_length,
        const std::uint8_t* data,
        std::uint64_t data_size,
        MtStorageResult* out_result)
    {
        try
        {
            return WriteBytesAtomic(
                path_utf8,
                path_length,
                data,
                data_size,
                out_result);
        }
        catch (const std::bad_alloc&)
        {
            SetResult(
                out_result,
                MT_STORAGE_OUT_OF_MEMORY,
                ERROR_NOT_ENOUGH_MEMORY,
                "Unable to allocate memory for the storage operation.");
            return MT_STORAGE_OUT_OF_MEMORY;
        }
        catch (...)
        {
            SetResult(
                out_result,
                MT_STORAGE_UNEXPECTED,
                0,
                "Unexpected native storage error while writing.");
            return MT_STORAGE_UNEXPECTED;
        }
    }
}
