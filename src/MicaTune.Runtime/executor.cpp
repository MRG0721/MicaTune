// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "micatune/runtime/executor.h"

#include <cstddef>
#include <functional>
#include <mutex>
#include <utility>

namespace micatune::runtime {

SerialExecutor::SerialExecutor()
    : _worker([this] { Run(); }) {}

SerialExecutor::~SerialExecutor() {
    FinishAndJoin();
}

bool SerialExecutor::Post(std::function<void()> task) {
    if (!task) {
        return false;
    }

    {
        std::lock_guard lock(_mutex);
        if (_stopping) {
            return false;
        }

        _tasks.push_back(std::move(task));
    }

    _condition.notify_one();
    return true;
}

void SerialExecutor::FinishAndJoin() {
    std::lock_guard finish_lock(_finish_mutex);
    {
        std::lock_guard lock(_mutex);
        _stopping = true;
    }

    _condition.notify_all();
    if (_worker.joinable()) {
        _worker.join();
    }
}

std::size_t SerialExecutor::PendingCount() const {
    std::lock_guard lock(_mutex);
    return _tasks.size();
}

void SerialExecutor::Run() {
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
            // A failed task must not terminate the executor worker.
        }
    }
}

} // namespace micatune::runtime
