// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "micatune/runtime/cancellation.h"

#include <cstdint>
#include <functional>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace micatune::runtime {

namespace detail {

struct CancellationState {
    mutable std::mutex mutex;
    bool cancelled = false;
    std::uint64_t next_id = 1;
    std::unordered_map<std::uint64_t, std::function<void()>> callbacks;
};

} // namespace detail

namespace {

void Unregister(
    const std::shared_ptr<detail::CancellationState>& state,
    std::uint64_t id) noexcept {
    if (!state || id == 0) {
        return;
    }

    std::lock_guard lock(state->mutex);
    state->callbacks.erase(id);
}

} // namespace

CancellationRegistration::CancellationRegistration(
    std::shared_ptr<detail::CancellationState> state,
    std::uint64_t id) noexcept
    : _state(std::move(state)),
      _id(id) {}

CancellationRegistration::~CancellationRegistration() {
    Reset();
}

CancellationRegistration::CancellationRegistration(
    CancellationRegistration&& other) noexcept
    : _state(std::move(other._state)),
      _id(std::exchange(other._id, 0)) {}

CancellationRegistration& CancellationRegistration::operator=(
    CancellationRegistration&& other) noexcept {
    if (this == &other) {
        return *this;
    }

    Reset();
    _state = std::move(other._state);
    _id = std::exchange(other._id, 0);
    return *this;
}

void CancellationRegistration::Reset() noexcept {
    try {
        Unregister(_state, _id);
    } catch (...) {
        // Cancellation cleanup must remain noexcept.
    }

    _state.reset();
    _id = 0;
}

CancellationToken::CancellationToken(
    std::shared_ptr<detail::CancellationState> state) noexcept
    : _state(std::move(state)) {}

bool CancellationToken::IsCancellationRequested() const noexcept {
    if (!_state) {
        return false;
    }

    std::lock_guard lock(_state->mutex);
    return _state->cancelled;
}

CancellationRegistration CancellationToken::Register(
    std::function<void()> callback) const {
    if (!_state || !callback) {
        return {};
    }

    std::uint64_t id = 0;
    bool invoke_immediately = false;
    {
        std::lock_guard lock(_state->mutex);
        if (_state->cancelled) {
            invoke_immediately = true;
        } else {
            id = _state->next_id++;
            _state->callbacks.emplace(id, std::move(callback));
        }
    }

    if (invoke_immediately) {
        try {
            callback();
        } catch (...) {
            // Cancellation notifications must not escape.
        }
        return {};
    }

    return CancellationRegistration(_state, id);
}

CancellationTokenSource::CancellationTokenSource()
    : _state(std::make_shared<detail::CancellationState>()) {}

CancellationToken CancellationTokenSource::Token() const noexcept {
    return CancellationToken(_state);
}

bool CancellationTokenSource::IsCancellationRequested() const noexcept {
    if (!_state) {
        return false;
    }

    std::lock_guard lock(_state->mutex);
    return _state->cancelled;
}

void CancellationTokenSource::Cancel() noexcept {
    if (!_state) {
        return;
    }

    std::vector<std::function<void()>> callbacks;
    try {
        {
            std::lock_guard lock(_state->mutex);
            if (_state->cancelled) {
                return;
            }

            _state->cancelled = true;
            callbacks.reserve(_state->callbacks.size());
            for (auto& [id, callback] : _state->callbacks) {
                static_cast<void>(id);
                callbacks.push_back(std::move(callback));
            }
            _state->callbacks.clear();
        }

        for (const auto& callback : callbacks) {
            try {
                callback();
            } catch (...) {
                // Cancellation notifications must not escape.
            }
        }
    } catch (...) {
        // Cancellation remains best-effort and noexcept.
    }
}

} // namespace micatune::runtime
