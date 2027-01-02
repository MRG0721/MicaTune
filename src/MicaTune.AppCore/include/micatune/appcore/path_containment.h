// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "micatune/appcore/library_file_system.h"
#include "micatune/appcore/models.h"
#include "micatune/runtime/result.h"

namespace micatune::appcore {

[[nodiscard]] runtime::Result<playback::RelativePath>
TryGetContainedRelativePath(
    const playback::FilePath& root_path,
    const playback::FilePath& full_path,
    const ILibraryFileSystem& file_system);

} // namespace micatune::appcore
