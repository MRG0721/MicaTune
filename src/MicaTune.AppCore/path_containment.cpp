// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "micatune/appcore/path_containment.h"

#include "mapping_utils.h"

#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace micatune::appcore {

namespace {

namespace runtime = micatune::runtime;
using playback::FilePath;
using playback::RelativePath;

bool CollectComponents(
    const FilePath& path,
    std::vector<std::string>& components) {
    const auto relative = path.relative_path();
    for (const auto& component : relative) {
        if (component.empty() || component == ".") {
            continue;
        }
        if (component == "..") {
            return false;
        }

        components.push_back(detail::PathToUtf8(component));
    }
    return true;
}

bool SameRoot(
    const FilePath& left,
    const FilePath& right,
    const ILibraryFileSystem& file_system) {
    return file_system.ComparePaths(
               FilePath(left.root_name()),
               FilePath(right.root_name()))
            == 0
        && file_system.ComparePaths(
               FilePath(left.root_directory()),
               FilePath(right.root_directory()))
            == 0;
}

} // namespace

runtime::Result<RelativePath> TryGetContainedRelativePath(
    const FilePath& root_path,
    const FilePath& full_path,
    const ILibraryFileSystem& file_system) {
    if (root_path.empty() || full_path.empty()) {
        return runtime::Result<RelativePath>::Failure(
            runtime::ErrorCode::Validation,
            "Root and candidate paths must not be empty.");
    }

    try {
        const auto normalized_root =
            root_path.lexically_normal();
        const auto normalized_full =
            full_path.lexically_normal();
        if (!normalized_root.is_absolute()
            || !normalized_full.is_absolute()
            || !SameRoot(
                normalized_root,
                normalized_full,
                file_system)) {
            return runtime::Result<RelativePath>::Failure(
                runtime::ErrorCode::Validation,
                "The candidate path is outside the root.");
        }

        std::vector<std::string> root_components;
        std::vector<std::string> full_components;
        if (!CollectComponents(normalized_root, root_components)
            || !CollectComponents(normalized_full, full_components)
            || root_components.size() >= full_components.size()) {
            return runtime::Result<RelativePath>::Failure(
                runtime::ErrorCode::Validation,
                "The candidate path is not a child of the root.");
        }

        for (std::size_t index = 0;
             index < root_components.size();
             ++index) {
            if (file_system.ComparePaths(
                    FilePath(root_components[index]),
                    FilePath(full_components[index]))
                != 0) {
                return runtime::Result<RelativePath>::Failure(
                    runtime::ErrorCode::Validation,
                    "The candidate path is outside the root.");
            }
        }

        RelativePath relative;
        for (std::size_t index = root_components.size();
             index < full_components.size();
             ++index) {
            relative /= FilePath(full_components[index]);
        }

        if (relative.empty()) {
            return runtime::Result<RelativePath>::Failure(
                runtime::ErrorCode::Validation,
                "The candidate path is not a child of the root.");
        }

        return runtime::Result<RelativePath>::Success(
            std::move(relative));
    } catch (...) {
        return runtime::Result<RelativePath>::Failure(
            runtime::ErrorCode::Validation,
            "Unable to compare filesystem paths.");
    }
}

} // namespace micatune::appcore
