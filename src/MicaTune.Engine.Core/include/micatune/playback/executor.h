// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

namespace micatune::playback {

class IPlaybackExecutor {
public:
    virtual ~IPlaybackExecutor() = default;
    virtual void Post(std::function<void()> task) = 0;
    virtual void FinishAndJoin() = 0;
};

class SerialPlaybackExecutor final : public IPlaybackExecutor {
public:
    SerialPlaybackExecutor();
    ~SerialPlaybackExecutor() override;

    SerialPlaybackExecutor(const SerialPlaybackExecutor&) = delete;
    SerialPlaybackExecutor& operator=(const SerialPlaybackExecutor&) = delete;

    void Post(std::function<void()> task) override;
    void FinishAndJoin() override;

private:
    void Run();

    std::mutex _mutex;
    std::condition_variable _condition;
    std::deque<std::function<void()>> _tasks;
    std::thread _worker;
    bool _stopping = false;
};

} // namespace micatune::playback
