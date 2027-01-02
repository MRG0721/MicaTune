// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "micatune/appcore/models.h"
#include "micatune/runtime/result.h"

namespace micatune::appcore {

inline constexpr std::uint32_t kAutoExecSchemaVersion = 1;
inline constexpr std::uint32_t kPlaybackStateSchemaVersion = 1;
inline constexpr std::uint32_t kLibrarySchemaVersion = 2;

[[nodiscard]] runtime::Result<AppPreferences> ParseAutoExecConfig(
    std::string_view text);
[[nodiscard]] runtime::Result<std::string> SerializeAutoExecConfig(
    const AppPreferences& preferences);

[[nodiscard]] runtime::Result<AppPlaybackState> ParsePlaybackStateConfig(
    std::string_view text);
[[nodiscard]] runtime::Result<std::string> SerializePlaybackStateConfig(
    const AppPlaybackState& state);

[[nodiscard]] runtime::Result<LibraryState> ParseLibraryConfig(
    std::string_view text);
[[nodiscard]] runtime::Result<std::string> SerializeLibraryConfig(
    const LibraryState& state);

} // namespace micatune::appcore
