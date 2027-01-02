// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <deque>
#include <functional>
#include <mutex>
#include <utility>

#include "micatune/playback/executor.h"

namespace MicaTune::Engine::Core::Tests {

class ManualPlaybackExecutor final
    : public micatune::playback::IPlaybackExecutor {
public:
    void Post(std::function<void()> task) override {
        if (!task) {
            return;
        }

        std::lock_guard lock(_mutex);
        if (_stopping) {
            return;
        }

        _tasks.push_back(std::move(task));
    }

    void FinishAndJoin() override {
        {
            std::lock_guard lock(_mutex);
            _stopping = true;
        }
        RunAll();
    }

    void RunAll() {
        for (;;) {
            std::function<void()> task;
            {
                std::lock_guard lock(_mutex);
                if (_tasks.empty()) {
                    return;
                }

                task = std::move(_tasks.front());
                _tasks.pop_front();
            }

            task();
        }
    }

private:
    std::mutex _mutex;
    std::deque<std::function<void()>> _tasks;
    bool _stopping = false;
};

} // namespace MicaTune::Engine::Core::Tests
