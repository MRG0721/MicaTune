// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <optional>
#include <vector>

#include "micatune/appcore/models.h"
#include "micatune/runtime/result.h"

namespace micatune::appcore {

class ILibraryFileSystem {
public:
    virtual ~ILibraryFileSystem() = default;

    [[nodiscard]] virtual runtime::Result<playback::FilePath>
    NormalizeAbsolute(const playback::FilePath& path) = 0;

    [[nodiscard]] virtual runtime::Result<bool> IsFile(
        const playback::FilePath& path) = 0;

    [[nodiscard]] virtual runtime::Result<bool> IsDirectory(
        const playback::FilePath& path) = 0;

    [[nodiscard]] virtual runtime::Result<
        std::optional<playback::FilePath>>
    GetParentDirectory(const playback::FilePath& path) = 0;

    [[nodiscard]] virtual runtime::Result<
        std::vector<playback::FilePath>>
    EnumerateFilesRecursive(const playback::FilePath& folder_path) = 0;

    [[nodiscard]] virtual int ComparePaths(
        const playback::FilePath& left,
        const playback::FilePath& right) const = 0;
};

} // namespace micatune::appcore
