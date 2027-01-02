// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "micatune/playback/executor.h"

#include <utility>

namespace micatune::playback {

SerialPlaybackExecutor::SerialPlaybackExecutor()
    : _worker([this] { Run(); }) {}

SerialPlaybackExecutor::~SerialPlaybackExecutor() {
    FinishAndJoin();
}

void SerialPlaybackExecutor::Post(std::function<void()> task) {
    if (!task) {
        return;
    }

    {
        std::lock_guard lock(_mutex);
        if (_stopping) {
            return;
        }

        _tasks.push_back(std::move(task));
    }

    _condition.notify_one();
}

void SerialPlaybackExecutor::FinishAndJoin() {
    {
        std::lock_guard lock(_mutex);
        _stopping = true;
    }

    _condition.notify_all();
    if (_worker.joinable()) {
        _worker.join();
    }
}

void SerialPlaybackExecutor::Run() {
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

        task();
    }
}

} // namespace micatune::playback
