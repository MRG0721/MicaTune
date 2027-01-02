// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "micatune/runtime/result.h"

namespace micatune::appcore {

inline constexpr std::string_view kAutoExecConfigKey =
    "userdata/config/autoexec.cfg";
inline constexpr std::string_view kPlaybackStateConfigKey =
    "cache/playback-states.cfg";
inline constexpr std::string_view kLibraryConfigKey =
    "userdata/playlists/library.cfg";

class IConfigStore {
public:
    virtual ~IConfigStore() = default;

    [[nodiscard]] virtual runtime::Result<std::optional<std::string>>
    ReadAllBytes(std::string_view key) = 0;

    [[nodiscard]] virtual runtime::Result<void> WriteBytesAtomic(
        std::string_view key,
        std::string_view bytes) = 0;
};

} // namespace micatune::appcore
