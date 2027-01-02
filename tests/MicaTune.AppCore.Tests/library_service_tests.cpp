// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "micatune/appcore/appcore.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace AppCore = micatune::appcore;
namespace Playback = micatune::playback;
namespace Runtime = micatune::runtime;

namespace {

using FilePath = Playback::FilePath;
using RelativePath = Playback::RelativePath;

FilePath MakePath(std::string_view value) {
    const auto* begin =
        reinterpret_cast<const char8_t*>(value.data());
    return FilePath(std::u8string(begin, begin + value.size()));
}

std::string PathText(const FilePath& path) {
    const auto value = path.u8string();
    return std::string(
        reinterpret_cast<const char*>(value.data()),
        value.size());
}

std::string AsciiLower(std::string value) {
    for (auto& character : value) {
        if (character >= 'A' && character <= 'Z') {
            character = static_cast<char>(character - 'A' + 'a');
        }
    }
    return value;
}

std::vector<std::string> SplitComponents(std::string_view value) {
    std::vector<std::string> result;
    std::size_t start = 0;
    while (start <= value.size()) {
        const auto end = value.find('\\', start);
        const auto length =
            end == std::string_view::npos
                ? value.size() - start
                : end - start;
        if (length > 0) {
            result.emplace_back(value.substr(start, length));
        }
        if (end == std::string_view::npos) {
            break;
        }
        start = end + 1;
    }
    return result;
}

bool IsDriveRoot(std::string_view value) {
    return value.size() == 3
        && value[1] == ':'
        && value[2] == '\\'
        && std::isalpha(
            static_cast<unsigned char>(value[0]))
            != 0;
}

bool IsUncRoot(std::string_view value) {
    if (value.rfind("\\\\", 0) != 0 || value.size() <= 2) {
        return false;
    }
    const auto components = SplitComponents(value.substr(2));
    return components.size() == 2;
}

std::optional<std::string> NormalizeWindowsPath(
    std::string value) {
    if (value.empty()) {
        return std::nullopt;
    }

    std::replace(value.begin(), value.end(), '/', '\\');

    std::string root;
    std::string rest;
    bool unc = false;
    if (value.size() >= 2
        && value[1] == ':'
        && std::isalpha(
            static_cast<unsigned char>(value[0]))
            != 0) {
        root = value.substr(0, 2);
        root.push_back('\\');
        rest = value.substr(2);
    } else if (value.rfind("\\\\", 0) == 0) {
        const auto components =
            SplitComponents(value.substr(2));
        if (components.size() < 2) {
            return std::nullopt;
        }

        root = "\\\\" + components[0] + "\\" + components[1];
        unc = true;
        for (std::size_t index = 2;
             index < components.size();
             ++index) {
            rest.push_back('\\');
            rest.append(components[index]);
        }
    } else if (value.front() == '\\') {
        root = "C:\\";
        rest = value.substr(1);
    } else {
        root = "C:\\Work\\";
        rest = value;
    }

    std::vector<std::string> stack;
    for (auto component : SplitComponents(rest)) {
        if (component == ".") {
            continue;
        }
        if (component == "..") {
            if (!stack.empty()) {
                stack.pop_back();
            }
            continue;
        }
        stack.push_back(std::move(component));
    }

    if (stack.empty()) {
        return root;
    }

    if (!unc) {
        std::string result = root;
        for (std::size_t index = 0; index < stack.size(); ++index) {
            if (index > 0) {
                result.push_back('\\');
            }
            result.append(stack[index]);
        }
        return result;
    }

    std::string result = root;
    for (const auto& component : stack) {
        result.push_back('\\');
        result.append(component);
    }
    return result;
}

std::string CompareKey(const FilePath& path) {
    auto value = PathText(path);
    std::replace(value.begin(), value.end(), '/', '\\');
    while (value.size() > 1
        && value.back() == '\\'
        && !IsDriveRoot(value)) {
        value.pop_back();
    }
    return AsciiLower(std::move(value));
}

bool StartsWithPath(
    const std::string& prefix,
    const std::string& value) {
    if (prefix == "C:\\") {
        return value.size() > prefix.size()
            && value.rfind(prefix, 0) == 0;
    }
    return value.size() > prefix.size()
        && value.rfind(prefix + "\\", 0) == 0;
}

class MemoryLibraryFileSystem final
    : public AppCore::ILibraryFileSystem {
public:
    Runtime::Result<FilePath> NormalizeAbsolute(
        const FilePath& path) override {
        const auto normalized =
            NormalizeWindowsPath(PathText(path));
        if (!normalized.has_value()) {
            return Runtime::Result<FilePath>::Failure(
                Runtime::ErrorCode::Validation,
                "Unable to normalize path.");
        }
        return Runtime::Result<FilePath>::Success(
            MakePath(*normalized));
    }

    Runtime::Result<bool> IsFile(
        const FilePath& path) override {
        const auto normalized =
            NormalizeWindowsPath(PathText(path));
        return Runtime::Result<bool>::Success(
            normalized.has_value()
            && _file_keys.contains(AsciiLower(*normalized)));
    }

    Runtime::Result<bool> IsDirectory(
        const FilePath& path) override {
        const auto normalized =
            NormalizeWindowsPath(PathText(path));
        return Runtime::Result<bool>::Success(
            normalized.has_value()
            && _directory_keys.contains(AsciiLower(*normalized)));
    }

    Runtime::Result<std::optional<FilePath>> GetParentDirectory(
        const FilePath& path) override {
        const auto normalized =
            NormalizeWindowsPath(PathText(path));
        if (!normalized.has_value()
            || IsDriveRoot(*normalized)
            || IsUncRoot(*normalized)) {
            return Runtime::Result<
                std::optional<FilePath>>::Success(
                std::nullopt);
        }

        const auto separator = normalized->rfind('\\');
        if (separator == std::string::npos) {
            return Runtime::Result<
                std::optional<FilePath>>::Success(
                std::nullopt);
        }

        std::string parent;
        if (separator == 2
            && normalized->size() >= 3
            && (*normalized)[1] == ':') {
            parent = normalized->substr(0, 3);
        } else {
            parent = normalized->substr(0, separator);
        }
        return Runtime::Result<
            std::optional<FilePath>>::Success(
            MakePath(parent));
    }

    Runtime::Result<std::vector<FilePath>>
    EnumerateFilesRecursive(
        const FilePath& folder_path) override {
        const auto folder =
            NormalizeWindowsPath(PathText(folder_path));
        if (!folder.has_value()) {
            return Runtime::Result<
                std::vector<FilePath>>::Success({});
        }

        const auto folder_key = AsciiLower(*folder);
        std::vector<FilePath> result;
        for (const auto& file : _files) {
            if (!StartsWithPath(folder_key, AsciiLower(file))
                || ShouldSkip(file)) {
                continue;
            }
            result.push_back(MakePath(file));
        }
        return Runtime::Result<
            std::vector<FilePath>>::Success(
            std::move(result));
    }

    int ComparePaths(
        const FilePath& left,
        const FilePath& right) const override {
        const auto left_key = CompareKey(left);
        const auto right_key = CompareKey(right);
        if (left_key < right_key) {
            return -1;
        }
        if (left_key > right_key) {
            return 1;
        }
        return 0;
    }

    void AddDirectory(const std::string& path) {
        const auto normalized =
            NormalizeWindowsPath(path);
        if (!normalized.has_value()) {
            return;
        }

        auto current = *normalized;
        for (;;) {
            const auto key = AsciiLower(current);
            if (_directory_keys.insert(key).second) {
                _directories.insert(current);
            }
            if (IsDriveRoot(current) || IsUncRoot(current)) {
                break;
            }
            const auto separator = current.rfind('\\');
            if (separator == std::string::npos) {
                break;
            }
            if (separator == 2 && current[1] == ':') {
                current = current.substr(0, 3);
            } else {
                current = current.substr(0, separator);
            }
        }
    }

    void AddFile(
        const std::string& path,
        bool system_file = false) {
        const auto normalized =
            NormalizeWindowsPath(path);
        if (!normalized.has_value()) {
            return;
        }

        const auto separator = normalized->rfind('\\');
        if (separator != std::string::npos) {
            AddDirectory(normalized->substr(0, separator));
        }
        const auto key = AsciiLower(*normalized);
        if (_file_keys.insert(key).second) {
            _files.insert(*normalized);
        }
        if (system_file) {
            _system_files.insert(key);
        }
    }

    void MarkDirectoryReparse(const std::string& path) {
        const auto normalized =
            NormalizeWindowsPath(path);
        if (normalized.has_value()) {
            _reparse_directories.insert(
                AsciiLower(*normalized));
        }
    }

    bool FileExists(const std::string& path) const {
        const auto normalized =
            NormalizeWindowsPath(path);
        return normalized.has_value()
            && _file_keys.contains(AsciiLower(*normalized));
    }

    void RemoveFile(const std::string& path) {
        const auto normalized =
            NormalizeWindowsPath(path);
        if (normalized.has_value()) {
            const auto key = AsciiLower(*normalized);
            _file_keys.erase(key);
            _system_files.erase(key);
            const auto found = std::find_if(
                _files.begin(),
                _files.end(),
                [&key](const std::string& file) {
                    return AsciiLower(file) == key;
                });
            if (found != _files.end()) {
                _files.erase(found);
            }
        }
    }

private:
    bool ShouldSkip(const std::string& file) const {
        const auto file_key = AsciiLower(file);
        if (_system_files.contains(file_key)) {
            return true;
        }
        for (const auto& reparse : _reparse_directories) {
            if (StartsWithPath(reparse, file_key)) {
                return true;
            }
        }
        return false;
    }

    std::set<std::string> _files;
    std::set<std::string> _directories;
    std::set<std::string> _file_keys;
    std::set<std::string> _directory_keys;
    std::set<std::string> _system_files;
    std::set<std::string> _reparse_directories;
};

class MemoryConfigStore final : public AppCore::IConfigStore {
public:
    Runtime::Result<std::optional<std::string>> ReadAllBytes(
        std::string_view key) override {
        const auto found = Files.find(std::string(key));
        if (found == Files.end()) {
            return Runtime::Result<
                std::optional<std::string>>::Success(
                std::nullopt);
        }
        return Runtime::Result<
            std::optional<std::string>>::Success(
            found->second);
    }

    Runtime::Result<void> WriteBytesAtomic(
        std::string_view key,
        std::string_view bytes) override {
        ++WriteAttempts;
        const std::string name(key);
        if (FailWrites.contains(name)) {
            return Runtime::Result<void>::Failure(
                Runtime::ErrorCode::Io,
                "injected write failure");
        }
        Files[name] = std::string(bytes);
        return Runtime::Result<void>::Success();
    }

    std::map<std::string, std::string> Files;
    std::set<std::string> FailWrites;
    int WriteAttempts = 0;
};

class MemoryCoverCache final : public AppCore::ICoverCache {
public:
    bool Delete(Playback::TrackId track_id) noexcept override {
        Deleted.push_back(track_id);
        return Present.erase(track_id.value) > 0;
    }

    bool HasDeletion(std::uint64_t id) const {
        return std::any_of(
            Deleted.begin(),
            Deleted.end(),
            [id](Playback::TrackId deleted) {
                return deleted.value == id;
            });
    }

    std::set<std::uint64_t> Present;
    std::vector<Playback::TrackId> Deleted;
};

} // namespace

std::pair<int, int> RunLibraryServiceTests() {
    int checks = 0;
    int failures = 0;
    const auto check = [&checks, &failures](
                           bool condition,
                           const char* expression,
                           int line) {
        ++checks;
        if (condition) {
            return;
        }
        ++failures;
        std::cerr << "FAIL line " << line << ": "
                  << expression << '\n';
    };

#define CHECK(condition) check((condition), #condition, __LINE__)

    const std::array<std::string_view, 5> expected_extensions{
                ".mp3",
                ".flac",
                ".wav",
                ".m4a",
                ".aac"};
    CHECK(AppCore::kSupportedAudioExtensions
            == expected_extensions);

    {
        MemoryLibraryFileSystem file_system;
        const auto relative =
            AppCore::TryGetContainedRelativePath(
                MakePath("C:\\Music"),
                MakePath("C:\\Music\\Album\\Song.mp3"),
                file_system);
        CHECK(relative.IsOk());
        CHECK(relative.IsOk()
                && PathText(relative.Value())
                    == "Album\\Song.mp3");

        const auto drive_root =
            AppCore::TryGetContainedRelativePath(
                MakePath("C:\\"),
                MakePath("C:\\Music\\Song.mp3"),
                file_system);
        CHECK(drive_root.IsOk());
        CHECK(drive_root.IsOk()
                && PathText(drive_root.Value())
                    == "Music\\Song.mp3");

        CHECK(AppCore::TryGetContainedRelativePath(
            MakePath("C:\\Music"),
            MakePath("C:\\Music2\\Song.mp3"),
            file_system).IsError());
        CHECK(AppCore::TryGetContainedRelativePath(
            MakePath("C:\\"),
            MakePath("D:\\Music\\Song.mp3"),
            file_system).IsError());
        CHECK(AppCore::TryGetContainedRelativePath(
            MakePath("C:\\Music"),
            MakePath("C:\\Music"),
            file_system).IsError());
        CHECK(AppCore::TryGetContainedRelativePath(
            MakePath("C:\\Music"),
            MakePath("C:\\Music\\..\\Other\\Song.mp3"),
            file_system).IsError());

        const auto dot_name =
            AppCore::TryGetContainedRelativePath(
                MakePath("C:\\Music"),
                MakePath("C:\\Music\\..Song.mp3"),
                file_system);
        CHECK(dot_name.IsOk());
        CHECK(dot_name.IsOk()
                && PathText(dot_name.Value())
                    == "..Song.mp3");

        const auto unc =
            AppCore::TryGetContainedRelativePath(
                MakePath("\\\\server\\share\\"),
                MakePath("\\\\server\\share\\Music\\Song.mp3"),
                file_system);
        CHECK(unc.IsOk());
        CHECK(unc.IsOk()
                && PathText(unc.Value())
                    == "Music\\Song.mp3");
        CHECK(AppCore::TryGetContainedRelativePath(
            MakePath("\\\\server\\share"),
            MakePath("\\\\server\\share2\\Song.mp3"),
            file_system).IsError());
    }

    {
        MemoryConfigStore store;
        AppCore::ConfigFacade config(store);
        MemoryLibraryFileSystem file_system;
        MemoryCoverCache cover_cache;

        file_system.AddFile("C:\\Music\\B.wav");
        file_system.AddFile("C:\\Music\\A.wav");
        file_system.AddFile("C:\\Music\\C.wav");

        AppCore::LibraryService service(
            config,
            file_system,
            &cover_cache);
        const auto added = service.AddFiles(std::vector<FilePath>{
            MakePath("C:\\Music\\B.wav"),
            MakePath("C:\\Music\\A.wav"),
            MakePath("C:\\Music\\C.wav")});
        CHECK(added.IsSuccess());
        CHECK(added.save.has_value()
                && added.save->IsSuccess());
        CHECK(added.value.size() == 3);
        if (added.value.size() == 3) {
            CHECK(PathText(added.value[0].file_path)
                    == "C:\\Music\\A.wav");
            CHECK(PathText(added.value[1].file_path)
                    == "C:\\Music\\B.wav");
            CHECK(PathText(added.value[2].file_path)
                    == "C:\\Music\\C.wav");
            CHECK(added.value[0].id.value == 0);
            CHECK(added.value[1].id.value == 1);
            CHECK(added.value[2].id.value == 2);
            CHECK(added.value[0].title == "A");
            CHECK(added.value[0].file_name == "A.wav");
            CHECK(added.value[0].extension == "WAV");
        }
        CHECK(service.State().roots.size() == 1);
        CHECK(service.State().roots[0].id.value == 0);
        CHECK(service.State().tracks.size() == 3);
        CHECK(service.State().tracks[0].position == 0);
        CHECK(service.State().tracks[1].position == 1);
        CHECK(service.State().tracks[2].position == 2);

        const auto duplicate = service.AddFiles(
            std::vector<FilePath>{
                MakePath("C:\\Music\\a.WAV")});
        CHECK(duplicate.IsSuccess());
        CHECK(duplicate.value.empty());
        CHECK(service.State().tracks.size() == 3);

        AppCore::LibraryService restored_service(
            config,
            file_system,
            &cover_cache);
        const auto restored = restored_service.Restore();
        CHECK(restored.loaded_from_store);
        CHECK(restored.tracks.size() == 3);
        CHECK(PathText(restored.tracks[0].file_path)
                == "C:\\Music\\A.wav");
        CHECK(PathText(restored.tracks[2].file_path)
                == "C:\\Music\\C.wav");

        const auto removed =
            restored_service.RemoveTrack(
                Playback::TrackId{1});
        CHECK(removed.IsSuccess());
        CHECK(removed.value);
        CHECK(removed.save.has_value()
                && removed.save->IsSuccess());
        CHECK(cover_cache.HasDeletion(1));
        CHECK(restored_service.State().tracks.size() == 2);
        CHECK(restored_service.State().tracks[0].id.value == 0);
        CHECK(restored_service.State().tracks[1].id.value == 2);
        CHECK(restored_service.State().tracks[0].position == 0);
        CHECK(restored_service.State().tracks[1].position == 1);

        file_system.AddFile("C:\\Music\\D.wav");
        const auto readded = restored_service.AddFiles(
            std::vector<FilePath>{MakePath("C:\\Music\\D.wav")});
        CHECK(readded.IsSuccess());
        CHECK(readded.value.size() == 1);
        CHECK(readded.value.size() == 1
                && readded.value[0].id.value == 1);

        const auto cleared = restored_service.ClearTracks();
        CHECK(cleared.IsSuccess());
        CHECK(cleared.save.has_value()
                && cleared.save->IsSuccess());
        CHECK(restored_service.State().tracks.empty());
        CHECK(restored_service.State().roots.empty());
        CHECK(store.Files[std::string(
                AppCore::kLibraryConfigKey)]
                == "version 2\n");
        CHECK(cover_cache.HasDeletion(0));
        CHECK(cover_cache.HasDeletion(1));
        CHECK(cover_cache.HasDeletion(2));

        file_system.AddFile("C:\\Music\\E.wav");
        const auto after_clear = restored_service.AddFiles(
            std::vector<FilePath>{MakePath("C:\\Music\\E.wav")});
        CHECK(after_clear.IsSuccess());
        CHECK(after_clear.value.size() == 1);
        CHECK(after_clear.value.size() == 1
                && after_clear.value[0].id.value == 0);
        CHECK(!restored_service.State().roots.empty()
                && restored_service.State().roots[0].id.value == 0);

        cover_cache.Present = {0};
        file_system.RemoveFile("C:\\Music\\E.wav");
        AppCore::LibraryService cleanup_service(
            config,
            file_system,
            &cover_cache);
        const auto cleaned = cleanup_service.Restore();
        CHECK(cleaned.tracks.empty());
        CHECK(cleanup_service.State().roots.empty());
        CHECK(cleaned.save.has_value()
                && cleaned.save->IsSuccess());
        CHECK(cover_cache.HasDeletion(0));
    }

    {
        MemoryConfigStore store;
        AppCore::ConfigFacade config(store);
        MemoryLibraryFileSystem file_system;

        file_system.AddFile("C:\\Scan\\A.aac");
        file_system.AddFile("C:\\Scan\\A.flac");
        file_system.AddFile("C:\\Scan\\A.m4a");
        file_system.AddFile("C:\\Scan\\A.mp3");
        file_system.AddFile("C:\\Scan\\A.wav");
        file_system.AddFile("C:\\Scan\\Blocked.ogg");
        file_system.AddFile("C:\\Scan\\Blocked.opus");
        file_system.AddFile("C:\\Scan\\Sub\\Nested.mp3");
        file_system.AddFile(
            "C:\\Scan\\System.mp3",
            true);
        file_system.AddFile("C:\\Scan\\Link\\Hidden.mp3");
        file_system.MarkDirectoryReparse("C:\\Scan\\Link");

        AppCore::LibraryService service(config, file_system);
        const auto scanned =
            service.ScanFolder(MakePath("C:\\Scan"));
        CHECK(scanned.IsOk());
        CHECK(scanned.IsOk()
                && scanned.Value().size() == 6);
        if (scanned.IsOk()
            && scanned.Value().size() == 6) {
            CHECK(PathText(scanned.Value()[0])
                    == "C:\\Scan\\A.aac");
            CHECK(PathText(scanned.Value()[4])
                    == "C:\\Scan\\A.wav");
            CHECK(PathText(scanned.Value()[5])
                    == "C:\\Scan\\Sub\\Nested.mp3");
        }

        file_system.AddFile("C:\\Folder\\A.wav");
        file_system.AddFile("C:\\Folder\\B.wav");
        file_system.AddFile("C:\\Folder\\C.wav");

        const auto added = service.AddScannedFolder(
            MakePath("C:\\Folder"),
            std::vector<FilePath>{
                MakePath("C:\\Folder\\C.wav"),
                MakePath("C:\\Folder\\A.wav"),
                MakePath("C:\\Folder\\B.wav")
            });
        CHECK(added.IsSuccess());
        CHECK(added.value.size() == 3);
        if (added.value.size() == 3) {
            CHECK(PathText(added.value[0].file_path)
                    == "C:\\Folder\\A.wav");
            CHECK(PathText(added.value[1].file_path)
                    == "C:\\Folder\\B.wav");
            CHECK(PathText(added.value[2].file_path)
                    == "C:\\Folder\\C.wav");
            CHECK(added.value[0].id.value == 0);
            CHECK(added.value[1].id.value == 1);
            CHECK(added.value[2].id.value == 2);
        }

        const auto outside = service.AddScannedFolder(
            MakePath("C:\\Outside"),
            std::vector<FilePath>{
                MakePath("C:\\Folder\\A.wav")});
        CHECK(outside.IsSuccess());
        CHECK(outside.value.empty());
        CHECK(service.State().roots.size() == 1);

        const auto missing =
            service.ScanFolder(MakePath("C:\\Missing"));
        CHECK(missing.IsOk() && missing.Value().empty());
    }

    {
        MemoryConfigStore store;
        AppCore::ConfigFacade config(store);
        MemoryLibraryFileSystem file_system;
        file_system.AddFile("C:\\One\\A.wav");
        file_system.AddFile("C:\\Two\\B.wav");

        AppCore::LibraryService service(config, file_system);
        const auto added = service.AddFiles(
            std::vector<FilePath>{
                MakePath("C:\\Two\\B.wav"),
                MakePath("C:\\One\\A.wav")});
        CHECK(added.IsSuccess());
        CHECK(service.State().roots.size() == 2);
        CHECK(service.State().tracks.size() == 2);

        const auto removed =
            service.RemoveTrack(Playback::TrackId{1});
        CHECK(removed.IsSuccess() && removed.value);
        CHECK(service.State().roots.size() == 1);
        CHECK(service.State().roots.size() == 1
                && PathText(service.State().roots[0].path)
                    == "C:\\One");
    }

    {
        MemoryConfigStore store;
        AppCore::ConfigFacade config(store);
        MemoryLibraryFileSystem file_system;
        MemoryCoverCache cover_cache;

        file_system.AddFile("C:\\Legacy\\legacy.ogg");
        file_system.AddFile("C:\\Legacy\\legacy.opus");
        file_system.AddFile("C:\\Legacy\\keep.wav");

        AppCore::LibraryState legacy;
        legacy.roots.push_back(AppCore::LibraryRoot{
            Playback::RootId{0},
            MakePath("C:\\Legacy")});
        legacy.tracks = {
            AppCore::TrackEntry{
                Playback::TrackId{1},
                Playback::RootId{0},
                0,
                MakePath("legacy.ogg"),
                "legacy"},
            AppCore::TrackEntry{
                Playback::TrackId{2},
                Playback::RootId{0},
                1,
                MakePath("legacy.opus"),
                "legacy opus"},
            AppCore::TrackEntry{
                Playback::TrackId{3},
                Playback::RootId{0},
                2,
                MakePath("keep.wav"),
                "keep"}
        };
        CHECK(config.SaveLibrary(legacy).IsSuccess());
        cover_cache.Present = {1, 2, 3};

        AppCore::LibraryService service(
            config,
            file_system,
            &cover_cache);
        const auto restored = service.Restore();
        CHECK(restored.tracks.size() == 1);
        CHECK(restored.tracks.size() == 1
                && restored.tracks[0].id.value == 3);
        CHECK(restored.save.has_value()
                && restored.save->IsSuccess());
        CHECK(cover_cache.HasDeletion(1));
        CHECK(cover_cache.HasDeletion(2));
        CHECK(!cover_cache.HasDeletion(3));
        CHECK(file_system.FileExists("C:\\Legacy\\legacy.ogg"));
        CHECK(file_system.FileExists("C:\\Legacy\\legacy.opus"));
        const auto saved_library =
            store.Files[std::string(
                AppCore::kLibraryConfigKey)];
        CHECK(saved_library.find("legacy.ogg")
                == std::string::npos);
        CHECK(saved_library.find("legacy.opus")
                == std::string::npos);
        CHECK(saved_library.find("track 3 0 0")
                != std::string::npos);

        const std::string version_one =
            "version 1\n"
            "root a1b2c3d4 \"C:\\Music\"\n"
            "track 0123456789abcdef "
            "a1b2c3d4 \"Song.wav\" \"Song\"\n";
        store.Files[std::string(
            AppCore::kLibraryConfigKey)] = version_one;
        AppCore::LibraryService unsupported_service(
            config,
            file_system);
        const auto unsupported = unsupported_service.Restore();
        CHECK(unsupported.tracks.empty());
        CHECK(unsupported.config_error.has_value());
        CHECK(unsupported.config_error->code
                == Runtime::ErrorCode::Validation);
        CHECK(!unsupported.save.has_value());
        CHECK(store.Files[std::string(
                AppCore::kLibraryConfigKey)]
                == version_one);
    }

    {
        MemoryConfigStore store;
        AppCore::ConfigFacade config(store);
        MemoryLibraryFileSystem file_system;
        file_system.AddFile("C:\\Failure\\A.wav");
        store.FailWrites.insert(
            std::string(AppCore::kLibraryConfigKey));

        AppCore::LibraryService service(config, file_system);
        const auto added = service.AddFiles(
            std::vector<FilePath>{
                MakePath("C:\\Failure\\A.wav")});
        CHECK(added.IsSuccess());
        CHECK(added.value.size() == 1);
        CHECK(added.save.has_value()
                && !added.save->IsSuccess());
        CHECK(added.save.has_value()
                && added.save->scope
                    == AppCore::SaveScope::Library);
        CHECK(added.save.has_value()
                && added.save->error.code
                    == Runtime::ErrorCode::Io);
        CHECK(service.State().tracks.size() == 1);
        CHECK(service.Tracks().size() == 1);
        CHECK(!store.Files.contains(std::string(
            AppCore::kLibraryConfigKey)));
    }

#undef CHECK
    return {checks, failures};
}
