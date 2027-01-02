// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#include "micatune/runtime/executor.h"

namespace micatune::runtime {

class BoundedTaskPool final : public IExecutor {
public:
    BoundedTaskPool(
        std::size_t worker_count,
        std::size_t queue_capacity);
    ~BoundedTaskPool() override;

    BoundedTaskPool(const BoundedTaskPool&) = delete;
    BoundedTaskPool& operator=(const BoundedTaskPool&) = delete;

    bool Post(std::function<void()> task) override;
    void FinishAndJoin() override;

    [[nodiscard]] std::size_t WorkerCount() const noexcept;
    [[nodiscard]] std::size_t QueueCapacity() const noexcept;
    [[nodiscard]] std::size_t PendingCount() const;

private:
    void Run();

    const std::size_t _worker_count;
    const std::size_t _queue_capacity;
    mutable std::mutex _mutex;
    std::mutex _finish_mutex;
    std::condition_variable _condition;
    std::deque<std::function<void()>> _tasks;
    std::vector<std::thread> _workers;
    bool _stopping = false;
};

} // namespace micatune::runtime
