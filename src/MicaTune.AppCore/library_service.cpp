// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "micatune/appcore/library_service.h"

#include "micatune/appcore/path_containment.h"
#include "mapping_utils.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace micatune::appcore {

namespace {

namespace runtime = micatune::runtime;
using playback::FilePath;
using playback::RelativePath;
using playback::RootId;
using playback::TrackData;
using playback::TrackId;

std::string FileNameText(const FilePath& path) {
    return detail::PathToUtf8(path.filename());
}

std::string StemText(const FilePath& path) {
    return detail::PathToUtf8(path.stem());
}

std::string ExtensionDisplayText(const FilePath& path) {
    auto extension = detail::PathToUtf8(path.extension());
    if (!extension.empty() && extension.front() == '.') {
        extension.erase(extension.begin());
    }

    for (auto& character : extension) {
        if (character >= 'a' && character <= 'z') {
            character = static_cast<char>(character - 'a' + 'A');
        }
    }
    return extension;
}

bool NormalizeTrackPositions(LibraryState& state) {
    constexpr auto max_position =
        std::numeric_limits<std::int32_t>::max();
    if (state.tracks.size()
        > static_cast<std::size_t>(max_position) + 1) {
        return false;
    }

    for (std::size_t index = 0; index < state.tracks.size(); ++index) {
        state.tracks[index].position =
            static_cast<std::int32_t>(index);
    }
    return true;
}

LibraryRoot* FindRoot(LibraryState& state, RootId id) {
    const auto found = std::find_if(
        state.roots.begin(),
        state.roots.end(),
        [id](const LibraryRoot& root) {
            return root.id == id;
        });
    return found == state.roots.end() ? nullptr : &*found;
}

const LibraryRoot* FindRoot(const LibraryState& state, RootId id) {
    const auto found = std::find_if(
        state.roots.begin(),
        state.roots.end(),
        [id](const LibraryRoot& root) {
            return root.id == id;
        });
    return found == state.roots.end() ? nullptr : &*found;
}

bool IsExistingSupportedFile(
    ILibraryFileSystem& file_system,
    const FilePath& full_path) {
    if (!IsSupportedAudioFile(full_path)) {
        return false;
    }

    auto is_file = file_system.IsFile(full_path);
    return is_file.IsOk() && is_file.Value();
}

std::vector<FilePath> FilterExistingSupportedFiles(
    ILibraryFileSystem& file_system,
    std::span<const FilePath> file_paths) {
    std::vector<FilePath> candidates;
    candidates.reserve(file_paths.size());
    for (const auto& file_path : file_paths) {
        auto normalized = file_system.NormalizeAbsolute(file_path);
        if (normalized.IsError()
            || !IsExistingSupportedFile(
                file_system,
                normalized.Value())) {
            continue;
        }

        candidates.push_back(std::move(normalized.Value()));
    }
    return candidates;
}

class IdAllocator {
public:
    explicit IdAllocator(const std::unordered_set<std::uint64_t>& used)
        : _used(used) {
        std::vector<std::uint64_t> ordered(
            _used.begin(),
            _used.end());
        std::sort(ordered.begin(), ordered.end());

        std::uint64_t candidate = 0;
        for (const auto id : ordered) {
            if (id > candidate) {
                break;
            }
            if (id == candidate) {
                if (candidate
                    == std::numeric_limits<std::uint64_t>::max()) {
                    _exhausted = true;
                    break;
                }
                ++candidate;
            }
        }

        _candidate = candidate;
    }

    [[nodiscard]] std::optional<std::uint64_t> Next() {
        if (_exhausted) {
            return std::nullopt;
        }

        const auto allocated = _candidate;
        _used.insert(allocated);
        if (allocated == std::numeric_limits<std::uint64_t>::max()) {
            _exhausted = true;
            return allocated;
        }

        _candidate = allocated + 1;
        while (_used.contains(_candidate)) {
            if (_candidate
                == std::numeric_limits<std::uint64_t>::max()) {
                _exhausted = true;
                break;
            }
            ++_candidate;
        }
        return allocated;
    }

private:
    std::unordered_set<std::uint64_t> _used;
    std::uint64_t _candidate = 0;
    bool _exhausted = false;
};

std::unordered_set<std::uint64_t> RootIds(
    const LibraryState& state) {
    std::unordered_set<std::uint64_t> ids;
    ids.reserve(state.roots.size());
    for (const auto& root : state.roots) {
        ids.insert(root.id.value);
    }
    return ids;
}

std::unordered_set<std::uint64_t> TrackIds(
    const LibraryState& state) {
    std::unordered_set<std::uint64_t> ids;
    ids.reserve(state.tracks.size());
    for (const auto& track : state.tracks) {
        ids.insert(track.id.value);
    }
    return ids;
}

runtime::Result<RootId> GetOrCreateRoot(
    ILibraryFileSystem& file_system,
    LibraryState& state,
    const FilePath& directory,
    IdAllocator& allocator) {
    const auto existing = std::find_if(
        state.roots.begin(),
        state.roots.end(),
        [&file_system, &directory](const LibraryRoot& root) {
            return file_system.ComparePaths(root.path, directory) == 0;
        });
    if (existing != state.roots.end()) {
        return runtime::Result<RootId>::Success(existing->id);
    }

    const auto id = allocator.Next();
    if (!id.has_value()) {
        return runtime::Result<RootId>::Failure(
            runtime::ErrorCode::Unavailable,
            "No free root ID remains.");
    }

    state.roots.push_back(LibraryRoot{RootId{*id}, directory});
    return runtime::Result<RootId>::Success(RootId{*id});
}

runtime::Result<bool> AddTrackUnderRoot(
    ILibraryFileSystem& file_system,
    LibraryState& state,
    RootId root_id,
    const FilePath& full_path,
    IdAllocator& allocator,
    std::vector<TrackEntry>& added_tracks) {
    const auto* root = FindRoot(state, root_id);
    if (root == nullptr
        || !IsExistingSupportedFile(file_system, full_path)) {
        return runtime::Result<bool>::Success(false);
    }

    auto relative = TryGetContainedRelativePath(
        root->path,
        full_path,
        file_system);
    if (relative.IsError()) {
        return runtime::Result<bool>::Success(false);
    }

    const auto duplicate = std::find_if(
        state.tracks.begin(),
        state.tracks.end(),
        [&file_system, root_id, &relative](
            const TrackEntry& track) {
            return track.root_id == root_id
                && file_system.ComparePaths(
                       track.relative_path,
                       relative.Value())
                    == 0;
        });
    if (duplicate != state.tracks.end()) {
        return runtime::Result<bool>::Success(false);
    }

    const auto id = allocator.Next();
    if (!id.has_value()) {
        return runtime::Result<bool>::Failure(
            runtime::ErrorCode::Unavailable,
            "No free track ID remains.");
    }

    constexpr auto max_position =
        std::numeric_limits<std::int32_t>::max();
    if (state.tracks.size()
        > static_cast<std::size_t>(max_position)) {
        return runtime::Result<bool>::Failure(
            runtime::ErrorCode::Unavailable,
            "No free track position remains.");
    }

    TrackEntry entry{
        TrackId{*id},
        root_id,
        static_cast<std::int32_t>(state.tracks.size()),
        std::move(relative.Value()),
        StemText(full_path)};
    state.tracks.push_back(entry);
    added_tracks.push_back(std::move(entry));
    return runtime::Result<bool>::Success(true);
}

} // namespace

bool IsSupportedAudioFile(const FilePath& path) {
    const auto extension = detail::PathToUtf8(path.extension());
    for (const auto supported : kSupportedAudioExtensions) {
        if (detail::EqualsAsciiIgnoreCase(extension, supported)) {
            return true;
        }
    }
    return false;
}

LibraryService::LibraryService(
    ConfigFacade& config,
    ILibraryFileSystem& file_system,
    ICoverCache* cover_cache) noexcept
    : _config(config),
      _file_system(file_system),
      _cover_cache(cover_cache) {}

LibraryRestoreResult LibraryService::Restore() {
    _is_restored = true;
    _pending_restore_save.reset();

    auto loaded = _config.LoadLibrary();
    LibraryRestoreResult result;
    result.store_entry_missing = loaded.store_entry_missing;
    result.loaded_from_store = loaded.loaded_from_store;
    result.used_default = loaded.used_default;
    result.default_written = loaded.default_written;
    if (loaded.error.has_value()) {
        result.config_error = *loaded.error;
    }

    _state = std::move(loaded.value);
    bool changed = false;

    std::vector<LibraryRoot> valid_roots;
    valid_roots.reserve(_state.roots.size());
    for (auto& root : _state.roots) {
        auto normalized =
            _file_system.NormalizeAbsolute(root.path);
        bool valid = normalized.IsOk();
        if (valid) {
            auto is_directory =
                _file_system.IsDirectory(normalized.Value());
            valid = is_directory.IsOk()
                && is_directory.Value();
        }

        if (!valid) {
            changed = true;
            continue;
        }

        root.path = std::move(normalized.Value());
        valid_roots.push_back(std::move(root));
    }
    _state.roots = std::move(valid_roots);

    std::vector<TrackEntry> valid_tracks;
    valid_tracks.reserve(_state.tracks.size());
    for (auto& track : _state.tracks) {
        const auto* root = FindRoot(_state, track.root_id);
        FilePath full_path;
        if (root != nullptr
            && ResolveTrackPath(
                *root,
                track.relative_path,
                full_path)
            && IsExistingSupportedFile(_file_system, full_path)) {
            valid_tracks.push_back(std::move(track));
        } else {
            if (_cover_cache != nullptr) {
                static_cast<void>(
                    _cover_cache->Delete(track.id));
            }
            changed = true;
        }
    }
    _state.tracks = std::move(valid_tracks);
    static_cast<void>(NormalizeTrackPositions(_state));

    std::unordered_set<std::uint64_t> used_root_ids;
    used_root_ids.reserve(_state.tracks.size());
    for (const auto& track : _state.tracks) {
        used_root_ids.insert(track.root_id.value);
    }

    const auto root_count_before = _state.roots.size();
    std::erase_if(
        _state.roots,
        [&used_root_ids](const LibraryRoot& root) {
            return !used_root_ids.contains(root.id.value);
        });
    if (_state.roots.size() != root_count_before) {
        changed = true;
    }

    const bool save_needed = changed
        || (loaded.store_entry_missing
            && !loaded.default_written);
    if (save_needed) {
        result.save = SaveState();
    }

    result.tracks = BuildData();
    return result;
}

runtime::Result<std::vector<FilePath>>
LibraryService::ScanFolder(const FilePath& folder_path) {
    auto normalized =
        _file_system.NormalizeAbsolute(folder_path);
    if (normalized.IsError()) {
        return runtime::Result<std::vector<FilePath>>::Failure(
            normalized.GetError());
    }

    auto is_directory =
        _file_system.IsDirectory(normalized.Value());
    if (is_directory.IsError()) {
        return runtime::Result<std::vector<FilePath>>::Failure(
            is_directory.GetError());
    }
    if (!is_directory.Value()) {
        return runtime::Result<std::vector<FilePath>>::Success({});
    }

    auto entries =
        _file_system.EnumerateFilesRecursive(normalized.Value());
    if (entries.IsError()) {
        return runtime::Result<std::vector<FilePath>>::Failure(
            entries.GetError());
    }

    std::vector<FilePath> supported;
    supported.reserve(entries.Value().size());
    for (auto& entry : entries.Value()) {
        auto file_path = _file_system.NormalizeAbsolute(entry);
        if (file_path.IsError()
            || !IsExistingSupportedFile(
                _file_system,
                file_path.Value())) {
            continue;
        }
        supported.push_back(std::move(file_path.Value()));
    }

    std::sort(
        supported.begin(),
        supported.end(),
        [this](const FilePath& left, const FilePath& right) {
            return _file_system.ComparePaths(left, right) < 0;
        });
    return runtime::Result<std::vector<FilePath>>::Success(
        std::move(supported));
}

LibraryOperationResult<std::vector<TrackData>>
LibraryService::AddFiles(std::span<const FilePath> file_paths) {
    EnsureRestored();
    auto save = TakePendingRestoreSave();

    auto candidates = FilterExistingSupportedFiles(
        _file_system,
        file_paths);
    std::sort(
        candidates.begin(),
        candidates.end(),
        [this](const FilePath& left, const FilePath& right) {
            const auto name_comparison = _file_system.ComparePaths(
                left.filename(),
                right.filename());
            if (name_comparison != 0) {
                return name_comparison < 0;
            }
            return _file_system.ComparePaths(left, right) < 0;
        });

    auto working = _state;
    IdAllocator root_allocator(RootIds(working));
    IdAllocator track_allocator(TrackIds(working));
    std::vector<TrackEntry> added;
    bool changed = false;

    for (const auto& full_path : candidates) {
        auto parent = _file_system.GetParentDirectory(full_path);
        if (parent.IsError() || !parent.Value().has_value()) {
            continue;
        }

        auto normalized_root =
            _file_system.NormalizeAbsolute(*parent.Value());
        if (normalized_root.IsError()) {
            continue;
        }

        auto root_id = GetOrCreateRoot(
            _file_system,
            working,
            normalized_root.Value(),
            root_allocator);
        if (root_id.IsError()) {
            return LibraryOperationResult<
                std::vector<TrackData>>::Failure(
                root_id.GetError());
        }

        auto added_result = AddTrackUnderRoot(
            _file_system,
            working,
            root_id.Value(),
            full_path,
            track_allocator,
            added);
        if (added_result.IsError()) {
            return LibraryOperationResult<
                std::vector<TrackData>>::Failure(
                added_result.GetError());
        }
        changed = changed || added_result.Value();
    }

    if (changed) {
        _state = std::move(working);
        save = SaveState();
    }

    return LibraryOperationResult<
        std::vector<TrackData>>::Success(
        BuildDataFor(_state, added),
        std::move(save));
}

LibraryOperationResult<std::vector<TrackData>>
LibraryService::AddScannedFolder(
    const FilePath& folder_path,
    std::span<const FilePath> files) {
    EnsureRestored();
    auto save = TakePendingRestoreSave();

    auto normalized_folder =
        _file_system.NormalizeAbsolute(folder_path);
    if (normalized_folder.IsError()) {
        return LibraryOperationResult<
            std::vector<TrackData>>::Failure(
            normalized_folder.GetError());
    }

    auto is_directory =
        _file_system.IsDirectory(normalized_folder.Value());
    if (is_directory.IsError()
        || !is_directory.Value()) {
        return LibraryOperationResult<
            std::vector<TrackData>>::Success(
            {},
            std::move(save));
    }

    auto candidates = FilterExistingSupportedFiles(
        _file_system,
        files);
    std::sort(
        candidates.begin(),
        candidates.end(),
        [this](const FilePath& left, const FilePath& right) {
            return _file_system.ComparePaths(left, right) < 0;
        });

    auto working = _state;
    IdAllocator root_allocator(RootIds(working));
    IdAllocator track_allocator(TrackIds(working));
    auto root_id = GetOrCreateRoot(
        _file_system,
        working,
        normalized_folder.Value(),
        root_allocator);
    if (root_id.IsError()) {
        return LibraryOperationResult<
            std::vector<TrackData>>::Failure(
            root_id.GetError());
    }

    std::vector<TrackEntry> added;
    bool changed = false;
    for (const auto& full_path : candidates) {
        auto added_result = AddTrackUnderRoot(
            _file_system,
            working,
            root_id.Value(),
            full_path,
            track_allocator,
            added);
        if (added_result.IsError()) {
            return LibraryOperationResult<
                std::vector<TrackData>>::Failure(
                added_result.GetError());
        }
        changed = changed || added_result.Value();
    }

    if (changed) {
        _state = std::move(working);
        save = SaveState();
    }

    return LibraryOperationResult<
        std::vector<TrackData>>::Success(
        BuildDataFor(_state, added),
        std::move(save));
}

LibraryOperationResult<bool> LibraryService::RemoveTrack(
    TrackId track_id) {
    EnsureRestored();
    auto save = TakePendingRestoreSave();

    const auto found = std::find_if(
        _state.tracks.begin(),
        _state.tracks.end(),
        [track_id](const TrackEntry& track) {
            return track.id == track_id;
        });
    if (found == _state.tracks.end()) {
        return LibraryOperationResult<bool>::Success(
            false,
            std::move(save));
    }

    const auto removed = *found;
    _state.tracks.erase(found);
    static_cast<void>(NormalizeTrackPositions(_state));

    const auto root_in_use = std::any_of(
        _state.tracks.begin(),
        _state.tracks.end(),
        [&removed](const TrackEntry& track) {
            return track.root_id == removed.root_id;
        });
    if (!root_in_use) {
        std::erase_if(
            _state.roots,
            [&removed](const LibraryRoot& root) {
                return root.id == removed.root_id;
            });
    }

    if (_cover_cache != nullptr) {
        static_cast<void>(_cover_cache->Delete(removed.id));
    }
    save = SaveState();
    return LibraryOperationResult<bool>::Success(
        true,
        std::move(save));
}

LibraryOperationResult<std::monostate>
LibraryService::ClearTracks() {
    EnsureRestored();
    auto save = TakePendingRestoreSave();

    if (_cover_cache != nullptr) {
        for (const auto& track : _state.tracks) {
            static_cast<void>(_cover_cache->Delete(track.id));
        }
    }

    _state = LibraryState{};
    _is_restored = true;
    save = SaveState();
    return LibraryOperationResult<std::monostate>::Success(
        {},
        std::move(save));
}

std::vector<TrackData> LibraryService::Tracks() {
    EnsureRestored();
    return BuildData();
}

const LibraryState& LibraryService::State() const noexcept {
    return _state;
}

bool LibraryService::IsRestored() const noexcept {
    return _is_restored;
}

void LibraryService::EnsureRestored() {
    if (_is_restored) {
        return;
    }

    auto restored = Restore();
    if (restored.save.has_value()) {
        _pending_restore_save = restored.save;
    }
}

std::optional<SaveResult>
LibraryService::TakePendingRestoreSave() {
    auto save = std::move(_pending_restore_save);
    _pending_restore_save.reset();
    return save;
}

SaveResult LibraryService::SaveState() {
    return _config.SaveLibrary(_state);
}

bool LibraryService::ResolveTrackPath(
    const LibraryRoot& root,
    const RelativePath& relative_path,
    FilePath& full_path) const {
    if (relative_path.empty()
        || relative_path.is_absolute()
        || relative_path.has_root_path()) {
        return false;
    }

    auto normalized = _file_system.NormalizeAbsolute(
        root.path / relative_path);
    if (normalized.IsError()) {
        return false;
    }

    auto contained = TryGetContainedRelativePath(
        root.path,
        normalized.Value(),
        _file_system);
    if (contained.IsError()) {
        return false;
    }

    full_path = std::move(normalized.Value());
    return true;
}

std::vector<TrackData> LibraryService::BuildData() const {
    return BuildDataFor(_state, _state.tracks);
}

std::vector<TrackData> LibraryService::BuildDataFor(
    const LibraryState& state,
    const std::vector<TrackEntry>& tracks) const {
    std::vector<TrackData> result;
    result.reserve(tracks.size());

    for (const auto& track : tracks) {
        const auto* root = FindRoot(state, track.root_id);
        FilePath full_path;
        if (root == nullptr
            || !ResolveTrackPath(
                *root,
                track.relative_path,
                full_path)) {
            continue;
        }

        result.push_back(TrackData{
            track.id,
            root->id,
            track.relative_path,
            std::move(full_path),
            track.title,
            FileNameText(track.relative_path),
            ExtensionDisplayText(track.relative_path)});
    }
    return result;
}

} // namespace micatune::appcore
