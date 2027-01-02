// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

namespace micatune::runtime {

class IExecutor {
public:
    virtual ~IExecutor() = default;
    virtual bool Post(std::function<void()> task) = 0;
    virtual void FinishAndJoin() = 0;
};

class SerialExecutor final : public IExecutor {
public:
    SerialExecutor();
    ~SerialExecutor() override;

    SerialExecutor(const SerialExecutor&) = delete;
    SerialExecutor& operator=(const SerialExecutor&) = delete;

    bool Post(std::function<void()> task) override;
    void FinishAndJoin() override;

    [[nodiscard]] std::size_t PendingCount() const;

private:
    void Run();

    mutable std::mutex _mutex;
    std::mutex _finish_mutex;
    std::condition_variable _condition;
    std::deque<std::function<void()>> _tasks;
    std::thread _worker;
    bool _stopping = false;
};

} // namespace micatune::runtime
