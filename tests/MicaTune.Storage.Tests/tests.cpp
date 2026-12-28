// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>

#include "MicaTune.Storage.Native.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    int g_checks = 0;
    int g_failures = 0;

    void Check(bool condition, std::string_view expression, int line)
    {
        ++g_checks;
        if (condition)
        {
            return;
        }

        ++g_failures;
        std::cerr << "FAIL line " << line << ": " << expression << '\n';
    }

#define CHECK(expression) Check((expression), #expression, __LINE__)

    std::string ToUtf8(std::wstring_view value)
    {
        if (value.empty())
        {
            return {};
        }

        const auto required = WideCharToMultiByte(
            CP_UTF8,
            WC_ERR_INVALID_CHARS,
            value.data(),
            static_cast<int>(value.size()),
            nullptr,
            0,
            nullptr,
            nullptr);
        if (required <= 0)
        {
            return {};
        }

        std::string result(static_cast<std::size_t>(required), '\0');
        const auto written = WideCharToMultiByte(
            CP_UTF8,
            WC_ERR_INVALID_CHARS,
            value.data(),
            static_cast<int>(value.size()),
            result.data(),
            required,
            nullptr,
            nullptr);
        if (written != required)
        {
            return {};
        }

        return result;
    }

    std::int32_t ReadFile(
        const std::wstring& path,
        std::vector<std::uint8_t>& bytes,
        MtStorageResult& result)
    {
        bytes.clear();
        const auto utf8 = ToUtf8(path);
        std::uint8_t* data = nullptr;
        std::uint64_t size = 0;
        const auto code = mt_storage_read_all_utf8(
            reinterpret_cast<const std::uint8_t*>(utf8.data()),
            utf8.size(),
            &data,
            &size,
            &result);
        if (data != nullptr && size > 0)
        {
            bytes.assign(data, data + static_cast<std::size_t>(size));
        }

        mt_storage_free(data);
        return code;
    }

    std::int32_t WriteFile(
        const std::wstring& path,
        std::string_view content,
        MtStorageResult& result)
    {
        const auto utf8 = ToUtf8(path);
        return mt_storage_write_atomic_utf8(
            reinterpret_cast<const std::uint8_t*>(utf8.data()),
            utf8.size(),
            reinterpret_cast<const std::uint8_t*>(content.data()),
            content.size(),
            &result);
    }

    bool ContainsTemporaryFile(const std::filesystem::path& directory)
    {
        for (const auto& entry : std::filesystem::directory_iterator(directory))
        {
            if (entry.path().filename().wstring().starts_with(
                L".micatune-storage-"))
            {
                return true;
            }
        }

        return false;
    }

    class TempDirectory
    {
    public:
        TempDirectory()
        {
            wchar_t tempRoot[MAX_PATH] = {};
            const auto length = GetTempPathW(MAX_PATH, tempRoot);
            if (length == 0 || length >= MAX_PATH)
            {
                return;
            }

            path_ = std::filesystem::path(tempRoot)
                / (L"MicaTuneStorageTests-"
                    + std::to_wstring(GetCurrentProcessId())
                    + L"-"
                    + std::to_wstring(GetTickCount64()));
            std::error_code error;
            std::filesystem::create_directories(path_, error);
        }

        TempDirectory(const TempDirectory&) = delete;
        TempDirectory& operator=(const TempDirectory&) = delete;

        ~TempDirectory()
        {
            std::error_code error;
            std::filesystem::remove_all(path_, error);
        }

        [[nodiscard]] const std::filesystem::path& Path() const noexcept
        {
            return path_;
        }

        [[nodiscard]] bool IsValid() const noexcept
        {
            return !path_.empty()
                && std::filesystem::is_directory(path_);
        }

    private:
        std::filesystem::path path_;
    };

    void TestWriteReadAndOverwrite(
        const std::filesystem::path& directory)
    {
        const auto path = (directory / L"测试-配置.cfg").wstring();
        constexpr std::string_view first =
            "version 1\n"
            "playlist_name \"夜曲\"\n";
        MtStorageResult result{};

        CHECK(WriteFile(path, first, result) == MT_STORAGE_OK);
        CHECK(result.code == MT_STORAGE_OK);
        CHECK(result.struct_size == sizeof(MtStorageResult));
        CHECK(result.abi_version == 1);

        std::vector<std::uint8_t> bytes;
        CHECK(ReadFile(path, bytes, result) == MT_STORAGE_OK);
        CHECK(std::string(bytes.begin(), bytes.end()) == first);
        CHECK(!ContainsTemporaryFile(directory));

        constexpr std::string_view second =
            "version 1\n"
            "volume 0.35\n";
        CHECK(WriteFile(path, second, result) == MT_STORAGE_OK);
        CHECK(ReadFile(path, bytes, result) == MT_STORAGE_OK);
        CHECK(std::string(bytes.begin(), bytes.end()) == second);
        CHECK(!ContainsTemporaryFile(directory));
    }

    void TestEmptyFile(const std::filesystem::path& directory)
    {
        const auto path = (directory / L"empty.cfg").wstring();
        MtStorageResult result{};
        CHECK(WriteFile(path, {}, result) == MT_STORAGE_OK);

        std::vector<std::uint8_t> bytes;
        CHECK(ReadFile(path, bytes, result) == MT_STORAGE_OK);
        CHECK(bytes.empty());
        CHECK(!ContainsTemporaryFile(directory));
    }

    void TestReadFailures(const std::filesystem::path& directory)
    {
        const auto missing = (directory / L"missing.cfg").wstring();
        MtStorageResult result{};
        std::vector<std::uint8_t> bytes;
        CHECK(ReadFile(missing, bytes, result)
            == MT_STORAGE_OPEN_READ_FAILED);
        CHECK(result.code == MT_STORAGE_OPEN_READ_FAILED);
        CHECK(result.message[0] != '\0');

        const std::uint8_t invalidUtf8Path[] = { 0xFF, 0xFE };
        std::uint8_t* data = reinterpret_cast<std::uint8_t*>(1);
        std::uint64_t size = 99;
        CHECK(mt_storage_read_all_utf8(
            invalidUtf8Path,
            sizeof(invalidUtf8Path),
            &data,
            &size,
            &result) == MT_STORAGE_INVALID_UTF8_PATH);
        CHECK(data == nullptr);
        CHECK(size == 0);

        CHECK(mt_storage_read_all_utf8(
            nullptr,
            0,
            &data,
            &size,
            &result) == MT_STORAGE_INVALID_ARGUMENT);
    }

    void TestInvalidWriteArguments(
        const std::filesystem::path& directory)
    {
        const auto path = (directory / L"invalid.cfg").wstring();
        const auto utf8 = ToUtf8(path);
        MtStorageResult result{};

        CHECK(mt_storage_write_atomic_utf8(
            reinterpret_cast<const std::uint8_t*>(utf8.data()),
            utf8.size(),
            nullptr,
            1,
            &result) == MT_STORAGE_INVALID_ARGUMENT);
        CHECK(result.code == MT_STORAGE_INVALID_ARGUMENT);

        const auto missingParent =
            (directory / L"missing-dir" / L"config.cfg").wstring();
        CHECK(WriteFile(missingParent, "version 1\n", result)
            == MT_STORAGE_CREATE_TEMP_FAILED);
        CHECK(!std::filesystem::exists(missingParent));
    }

    void TestReplaceFailurePreservesTarget(
        const std::filesystem::path& directory)
    {
        const auto path = (directory / L"locked.cfg").wstring();
        constexpr std::string_view original = "version 1\nvolume 0.8\n";
        constexpr std::string_view replacement = "version 1\nvolume 0.2\n";
        MtStorageResult result{};

        CHECK(WriteFile(path, original, result) == MT_STORAGE_OK);
        const HANDLE lock = CreateFileW(
            path.c_str(),
            GENERIC_READ,
            0,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        CHECK(lock != INVALID_HANDLE_VALUE);

        const auto code = WriteFile(path, replacement, result);
        CHECK(code == MT_STORAGE_REPLACE_FAILED);
        CHECK(result.code == MT_STORAGE_REPLACE_FAILED);

        if (lock != INVALID_HANDLE_VALUE)
        {
            CloseHandle(lock);
        }

        std::vector<std::uint8_t> bytes;
        CHECK(ReadFile(path, bytes, result) == MT_STORAGE_OK);
        CHECK(std::string(bytes.begin(), bytes.end()) == original);
        CHECK(!ContainsTemporaryFile(directory));
    }

    void TestDirectoryTargetFailsCleanly(
        const std::filesystem::path& directory)
    {
        const auto directoryTarget = directory / L"target-dir";
        std::error_code error;
        std::filesystem::create_directory(directoryTarget, error);
        CHECK(std::filesystem::is_directory(directoryTarget));

        MtStorageResult result{};
        CHECK(WriteFile(directoryTarget.wstring(), "version 1\n", result)
            == MT_STORAGE_REPLACE_FAILED);
        CHECK(std::filesystem::is_directory(directoryTarget));
        CHECK(!ContainsTemporaryFile(directory));
    }
}

int main()
{
    CHECK(mt_storage_abi_version() == 1);

    TempDirectory directory;
    CHECK(directory.IsValid());
    if (!directory.IsValid())
    {
        std::cerr << "FAILED to create test directory\n";
        return 1;
    }

    TestWriteReadAndOverwrite(directory.Path());
    TestEmptyFile(directory.Path());
    TestReadFailures(directory.Path());
    TestInvalidWriteArguments(directory.Path());
    TestReplaceFailurePreservesTarget(directory.Path());
    TestDirectoryTargetFailsCleanly(directory.Path());

    if (g_failures == 0)
    {
        std::cout << "PASS " << g_checks << " checks\n";
        return 0;
    }

    std::cerr << "FAILED " << g_failures << " of "
        << g_checks << " checks\n";
    return 1;
}
