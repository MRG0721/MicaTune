// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "micatune/appcore/config_facade.h"

#include "micatune/appcore/config_mappers.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace micatune::appcore {

namespace {

namespace runtime = micatune::runtime;

constexpr std::size_t ScopeIndex(SaveScope scope) noexcept {
    switch (scope) {
    case SaveScope::Preferences:
        return 0;
    case SaveScope::PlaybackState:
        return 1;
    case SaveScope::Library:
        return 2;
    }
    return 0;
}

template <typename T, typename Serializer, typename Parser>
SaveResult SaveValue(
    IConfigStore& store,
    SaveScope scope,
    std::string_view key,
    const T& value,
    Serializer serialize,
    Parser parse) {
    auto serialized = serialize(value);
    if (serialized.IsError()) {
        return SaveResult::Failure(scope, serialized.GetError());
    }

    auto round_trip = parse(serialized.Value());
    if (round_trip.IsError()) {
        return SaveResult::Failure(
            scope,
            runtime::Error::Make(
                round_trip.GetError().code,
                "Round-trip validation failed: "
                    + round_trip.GetError().message));
    }

    auto written = store.WriteBytesAtomic(key, serialized.Value());
    if (written.IsError()) {
        return SaveResult::Failure(scope, written.GetError());
    }

    return SaveResult::Success(scope);
}

template <typename T, typename Parser, typename Serializer>
ConfigLoadResult<T> LoadValue(
    IConfigStore& store,
    std::string_view key,
    SaveScope scope,
    Parser parse,
    Serializer serialize) {
    ConfigLoadResult<T> result;
    auto read = store.ReadAllBytes(key);
    if (read.IsError()) {
        result.error = read.GetError();
        return result;
    }

    if (!read.Value().has_value()) {
        result.store_entry_missing = true;
        const auto save = SaveValue(
            store,
            scope,
            key,
            result.value,
            serialize,
            parse);
        if (save.IsSuccess()) {
            result.default_written = true;
        } else {
            result.error = save.error;
        }
        return result;
    }

    auto parsed = parse(*read.Value());
    if (parsed.IsError()) {
        result.error = parsed.GetError();
        return result;
    }

    result.value = std::move(parsed.Value());
    result.loaded_from_store = true;
    result.used_default = false;
    return result;
}

} // namespace

ConfigFacade::ConfigFacade(IConfigStore& store) noexcept
    : _store(store) {}

SaveResult ConfigFacade::TrackSaveResult(SaveResult result) {
    if (result.IsSuccess()) {
        ResetFailure(result.scope);
        return result;
    }

    result.repeated_failure = MarkFailure(result.scope);
    return result;
}

bool ConfigFacade::MarkFailure(SaveScope scope) {
    const auto index = ScopeIndex(scope);
    std::lock_guard lock(_failure_mutex);
    const bool was_active = _failure_active[index];
    _failure_active[index] = true;
    return was_active;
}

void ConfigFacade::ResetFailure(SaveScope scope) {
    const auto index = ScopeIndex(scope);
    std::lock_guard lock(_failure_mutex);
    _failure_active[index] = false;
}

ConfigLoadResult<AppPreferences> ConfigFacade::LoadPreferences() {
    return LoadValue<AppPreferences>(
        _store,
        kAutoExecConfigKey,
        SaveScope::Preferences,
        ParseAutoExecConfig,
        SerializeAutoExecConfig);
}

SaveResult ConfigFacade::SavePreferences(
    const AppPreferences& preferences) {
    return TrackSaveResult(
        SaveValue(
            _store,
            SaveScope::Preferences,
            kAutoExecConfigKey,
            preferences,
            SerializeAutoExecConfig,
            ParseAutoExecConfig));
}

ConfigLoadResult<AppPlaybackState> ConfigFacade::LoadPlaybackState() {
    return LoadValue<AppPlaybackState>(
        _store,
        kPlaybackStateConfigKey,
        SaveScope::PlaybackState,
        ParsePlaybackStateConfig,
        SerializePlaybackStateConfig);
}

SaveResult ConfigFacade::SavePlaybackState(
    const AppPlaybackState& state) {
    return TrackSaveResult(
        SaveValue(
            _store,
            SaveScope::PlaybackState,
            kPlaybackStateConfigKey,
            state,
            SerializePlaybackStateConfig,
            ParsePlaybackStateConfig));
}

ConfigLoadResult<LibraryState> ConfigFacade::LoadLibrary() {
    return LoadValue<LibraryState>(
        _store,
        kLibraryConfigKey,
        SaveScope::Library,
        ParseLibraryConfig,
        SerializeLibraryConfig);
}

SaveResult ConfigFacade::SaveLibrary(const LibraryState& state) {
    return TrackSaveResult(
        SaveValue(
            _store,
            SaveScope::Library,
            kLibraryConfigKey,
            state,
            SerializeLibraryConfig,
            ParseLibraryConfig));
}

} // namespace micatune::appcore
