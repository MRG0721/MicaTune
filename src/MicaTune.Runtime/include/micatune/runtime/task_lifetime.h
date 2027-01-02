// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>

#include "micatune/runtime/cancellation.h"

namespace micatune::runtime {

namespace detail {
struct TaskLifetimeState;
}

class TaskLease {
public:
    TaskLease() noexcept = default;
    ~TaskLease();

    TaskLease(const TaskLease&) = delete;
    TaskLease& operator=(const TaskLease&) = delete;

    TaskLease(TaskLease&& other) noexcept;
    TaskLease& operator=(TaskLease&& other) noexcept;

    [[nodiscard]] explicit operator bool() const noexcept;
    void Reset() noexcept;

private:
    friend class TaskLifetime;

    explicit TaskLease(
        std::shared_ptr<detail::TaskLifetimeState> state) noexcept;

    std::shared_ptr<detail::TaskLifetimeState> _state;
};

class TaskLifetime {
public:
    TaskLifetime();
    ~TaskLifetime();

    TaskLifetime(const TaskLifetime&) = delete;
    TaskLifetime& operator=(const TaskLifetime&) = delete;

    [[nodiscard]] CancellationToken Token() const noexcept;
    [[nodiscard]] std::optional<TaskLease> TryAcquire() const noexcept;
    [[nodiscard]] std::function<void()> Bind(
        std::function<void()> task) const;

    void Cancel() noexcept;
    void WaitForIdle();
    [[nodiscard]] std::size_t ActiveCount() const noexcept;

private:
    std::shared_ptr<detail::TaskLifetimeState> _state;
};

} // namespace micatune::runtime
