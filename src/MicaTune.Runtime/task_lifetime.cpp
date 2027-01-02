// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "micatune/runtime/task_lifetime.h"

#include <condition_variable>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>

namespace micatune::runtime {

namespace detail {

struct TaskLifetimeState {
    mutable std::mutex mutex;
    std::condition_variable condition;
    CancellationTokenSource cancellation;
    bool cancelled = false;
    std::size_t active = 0;
};

} // namespace detail

namespace {

void ReleaseLease(
    const std::shared_ptr<detail::TaskLifetimeState>& state) noexcept {
    if (!state) {
        return;
    }

    try {
        std::lock_guard lock(state->mutex);
        if (state->active > 0) {
            --state->active;
        }
    } catch (...) {
        // Lease release must remain noexcept.
    }
    state->condition.notify_all();
}

} // namespace

TaskLease::TaskLease(
    std::shared_ptr<detail::TaskLifetimeState> state) noexcept
    : _state(std::move(state)) {}

TaskLease::~TaskLease() {
    Reset();
}

TaskLease::TaskLease(TaskLease&& other) noexcept
    : _state(std::move(other._state)) {}

TaskLease& TaskLease::operator=(TaskLease&& other) noexcept {
    if (this == &other) {
        return *this;
    }

    Reset();
    _state = std::move(other._state);
    return *this;
}

TaskLease::operator bool() const noexcept {
    return static_cast<bool>(_state);
}

void TaskLease::Reset() noexcept {
    if (!_state) {
        return;
    }

    auto state = std::move(_state);
    ReleaseLease(state);
}

TaskLifetime::TaskLifetime()
    : _state(std::make_shared<detail::TaskLifetimeState>()) {}

TaskLifetime::~TaskLifetime() {
    Cancel();
    WaitForIdle();
}

CancellationToken TaskLifetime::Token() const noexcept {
    return _state->cancellation.Token();
}

std::optional<TaskLease> TaskLifetime::TryAcquire() const noexcept {
    try {
        std::lock_guard lock(_state->mutex);
        if (_state->cancelled) {
            return std::nullopt;
        }

        ++_state->active;
        return TaskLease(_state);
    } catch (...) {
        return std::nullopt;
    }
}

std::function<void()> TaskLifetime::Bind(
    std::function<void()> task) const {
    if (!task) {
        return {};
    }

    const auto state = _state;
    return [state, task = std::move(task)]() {
        std::optional<TaskLease> acquired;
        try {
            std::lock_guard lock(state->mutex);
            if (state->cancelled) {
                return;
            }

            ++state->active;
            TaskLease lease(state);
            acquired.emplace(std::move(lease));
        } catch (...) {
            return;
        }

        task();
    };
}

void TaskLifetime::Cancel() noexcept {
    {
        std::lock_guard lock(_state->mutex);
        if (_state->cancelled) {
            return;
        }

        _state->cancelled = true;
    }

    _state->cancellation.Cancel();
    _state->condition.notify_all();
}

void TaskLifetime::WaitForIdle() {
    std::unique_lock lock(_state->mutex);
    _state->condition.wait(lock, [this] {
        return _state->active == 0;
    });
}

std::size_t TaskLifetime::ActiveCount() const noexcept {
    std::lock_guard lock(_state->mutex);
    return _state->active;
}

} // namespace micatune::runtime
