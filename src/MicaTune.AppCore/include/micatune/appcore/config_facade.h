// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <array>
#include <mutex>
#include <optional>
#include <utility>

#include "micatune/appcore/config_store.h"
#include "micatune/appcore/models.h"
#include "micatune/runtime/error.h"

namespace micatune::appcore {

template <typename T>
struct ConfigLoadResult {
    T value;
    bool store_entry_missing = false;
    bool loaded_from_store = false;
    bool used_default = true;
    bool default_written = false;
    std::optional<runtime::Error> error;
};

enum class SaveScope {
    Preferences,
    PlaybackState,
    Library
};

struct SaveResult {
    SaveScope scope = SaveScope::Preferences;
    bool saved = false;
    runtime::Error error;
    bool repeated_failure = false;

    [[nodiscard]] bool IsSuccess() const noexcept {
        return saved && error.IsOk();
    }

    [[nodiscard]] bool IsRepeatedFailure() const noexcept {
        return !saved && repeated_failure;
    }

    [[nodiscard]] bool ShouldNotify() const noexcept {
        return !saved && !repeated_failure;
    }

    explicit operator bool() const noexcept {
        return IsSuccess();
    }

    [[nodiscard]] static SaveResult Success(SaveScope scope) {
        return SaveResult{scope, true, runtime::Error::Ok(), false};
    }

    [[nodiscard]] static SaveResult Failure(
        SaveScope scope,
        runtime::Error error,
        bool repeated_failure = false) {
        return SaveResult{
            scope,
            false,
            error.IsError()
                ? std::move(error)
                : runtime::Error::Make(
                    runtime::ErrorCode::Unknown,
                    "A failed save requires a non-success error code."),
            repeated_failure};
    }
};

class ConfigFacade {
public:
    explicit ConfigFacade(IConfigStore& store) noexcept;

    [[nodiscard]] ConfigLoadResult<AppPreferences> LoadPreferences();
    [[nodiscard]] SaveResult SavePreferences(
        const AppPreferences& preferences);

    [[nodiscard]] ConfigLoadResult<AppPlaybackState> LoadPlaybackState();
    [[nodiscard]] SaveResult SavePlaybackState(
        const AppPlaybackState& state);

    [[nodiscard]] ConfigLoadResult<LibraryState> LoadLibrary();
    [[nodiscard]] SaveResult SaveLibrary(const LibraryState& state);

private:
    [[nodiscard]] SaveResult TrackSaveResult(SaveResult result);
    [[nodiscard]] bool MarkFailure(SaveScope scope);
    void ResetFailure(SaveScope scope);

    IConfigStore& _store;
    std::mutex _failure_mutex;
    std::array<bool, 3> _failure_active{};
};

} // namespace micatune::appcore
