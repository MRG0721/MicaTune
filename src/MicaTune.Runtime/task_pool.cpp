// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "micatune/runtime/task_pool.h"

#include <cstddef>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>

namespace micatune::runtime {

BoundedTaskPool::BoundedTaskPool(
    std::size_t worker_count,
    std::size_t queue_capacity)
    : _worker_count(worker_count),
      _queue_capacity(queue_capacity) {
    if (_worker_count == 0) {
        throw std::invalid_argument(
            "A bounded task pool requires at least one worker.");
    }
    if (_queue_capacity == 0) {
        throw std::invalid_argument(
            "A bounded task pool requires a non-zero queue capacity.");
    }

    try {
        _workers.reserve(_worker_count);
        for (std::size_t index = 0; index < _worker_count; ++index) {
            _workers.emplace_back([this] { Run(); });
        }
    } catch (...) {
        FinishAndJoin();
        throw;
    }
}

BoundedTaskPool::~BoundedTaskPool() {
    FinishAndJoin();
}

bool BoundedTaskPool::Post(std::function<void()> task) {
    if (!task) {
        return false;
    }

    {
        std::lock_guard lock(_mutex);
        if (_stopping || _tasks.size() >= _queue_capacity) {
            return false;
        }

        _tasks.push_back(std::move(task));
    }

    _condition.notify_one();
    return true;
}

void BoundedTaskPool::FinishAndJoin() {
    std::lock_guard finish_lock(_finish_mutex);
    {
        std::lock_guard lock(_mutex);
        _stopping = true;
    }

    _condition.notify_all();
    for (auto& worker : _workers) {
        if (worker.joinable()) {
            worker.join();
        }
    }
}

std::size_t BoundedTaskPool::WorkerCount() const noexcept {
    return _worker_count;
}

std::size_t BoundedTaskPool::QueueCapacity() const noexcept {
    return _queue_capacity;
}

std::size_t BoundedTaskPool::PendingCount() const {
    std::lock_guard lock(_mutex);
    return _tasks.size();
}

void BoundedTaskPool::Run() {
    for (;;) {
        std::function<void()> task;
        {
            std::unique_lock lock(_mutex);
            _condition.wait(lock, [this] {
                return _stopping || !_tasks.empty();
            });
            if (_tasks.empty()) {
                if (_stopping) {
                    return;
                }

                continue;
            }

            task = std::move(_tasks.front());
            _tasks.pop_front();
        }

        try {
            task();
        } catch (...) {
            // A failed task must not terminate a pool worker.
        }
    }
}

} // namespace micatune::runtime
