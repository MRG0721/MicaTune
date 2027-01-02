// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "micatune/appcore/config_facade.h"
#include "micatune/appcore/cover_cache.h"
#include "micatune/appcore/library_file_system.h"
#include "micatune/appcore/models.h"
#include "micatune/runtime/error.h"
#include "micatune/runtime/result.h"

namespace micatune::appcore {

inline constexpr std::array<std::string_view, 5> kSupportedAudioExtensions{
    ".mp3",
    ".flac",
    ".wav",
    ".m4a",
    ".aac"
};

[[nodiscard]] bool IsSupportedAudioFile(
    const playback::FilePath& path);

struct LibraryRestoreResult {
    std::vector<playback::TrackData> tracks;
    bool store_entry_missing = false;
    bool loaded_from_store = false;
    bool used_default = true;
    bool default_written = false;
    std::optional<runtime::Error> config_error;
    std::optional<SaveResult> save;
};

template <typename T>
struct LibraryOperationResult {
    T value{};
    std::optional<SaveResult> save;
    runtime::Error error = runtime::Error::Ok();

    [[nodiscard]] bool IsSuccess() const noexcept {
        return error.IsOk();
    }

    explicit operator bool() const noexcept {
        return IsSuccess();
    }

    [[nodiscard]] static LibraryOperationResult Success(
        T value,
        std::optional<SaveResult> save = std::nullopt) {
        return LibraryOperationResult{
            std::move(value),
            std::move(save),
            runtime::Error::Ok()};
    }

    [[nodiscard]] static LibraryOperationResult Failure(
        runtime::Error error) {
        return LibraryOperationResult{
            {},
            std::nullopt,
            error.IsError()
                ? std::move(error)
                : runtime::Error::Make(
                    runtime::ErrorCode::Unknown,
                    "A failed library operation requires an error.")};
    }
};

class LibraryService {
public:
    LibraryService(
        ConfigFacade& config,
        ILibraryFileSystem& file_system,
        ICoverCache* cover_cache = nullptr) noexcept;

    [[nodiscard]] LibraryRestoreResult Restore();

    [[nodiscard]] runtime::Result<std::vector<playback::FilePath>>
    ScanFolder(const playback::FilePath& folder_path);

    [[nodiscard]] LibraryOperationResult<
        std::vector<playback::TrackData>>
    AddFiles(std::span<const playback::FilePath> file_paths);

    [[nodiscard]] LibraryOperationResult<
        std::vector<playback::TrackData>>
    AddScannedFolder(
        const playback::FilePath& folder_path,
        std::span<const playback::FilePath> files);

    [[nodiscard]] LibraryOperationResult<bool> RemoveTrack(
        playback::TrackId track_id);

    [[nodiscard]] LibraryOperationResult<std::monostate> ClearTracks();

    [[nodiscard]] std::vector<playback::TrackData> Tracks();
    [[nodiscard]] const LibraryState& State() const noexcept;
    [[nodiscard]] bool IsRestored() const noexcept;

private:
    void EnsureRestored();
    [[nodiscard]] std::optional<SaveResult> TakePendingRestoreSave();
    [[nodiscard]] SaveResult SaveState();

    [[nodiscard]] bool ResolveTrackPath(
        const LibraryRoot& root,
        const playback::RelativePath& relative_path,
        playback::FilePath& full_path) const;

    [[nodiscard]] std::vector<playback::TrackData> BuildData() const;
    [[nodiscard]] std::vector<playback::TrackData> BuildDataFor(
        const LibraryState& state,
        const std::vector<TrackEntry>& tracks) const;

    ConfigFacade& _config;
    ILibraryFileSystem& _file_system;
    ICoverCache* _cover_cache = nullptr;
    LibraryState _state;
    bool _is_restored = false;
    std::optional<SaveResult> _pending_restore_save;
};

} // namespace micatune::appcore
