// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "micatune/runtime/runtime.h"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

namespace Runtime = micatune::runtime;

namespace {

int _checks = 0;
int _failures = 0;

void Check(bool condition, const char* expression, int line) {
    ++_checks;
    if (condition) {
        return;
    }

    ++_failures;
    std::cerr << "FAIL line " << line << ": " << expression << '\n';
}

#define CHECK(condition) Check((condition), #condition, __LINE__)

void TestErrorAndResult() {
    const auto ok = Runtime::Error::Ok();
    CHECK(ok.IsOk());
    CHECK(!ok.IsError());

    const auto failure = Runtime::Error::Make(
        Runtime::ErrorCode::Validation,
        "bad value");
    CHECK(failure.IsError());
    CHECK(failure.code == Runtime::ErrorCode::Validation);
    CHECK(failure.message == "bad value");

    auto value = Runtime::Result<int>::Success(42);
    CHECK(value.IsOk());
    CHECK(value.Value() == 42);

    auto failed = Runtime::Result<int>::Failure(
        Runtime::ErrorCode::Io,
        "read failed");
    CHECK(failed.IsError());
    CHECK(failed.GetError().code == Runtime::ErrorCode::Io);

    const auto normalized = Runtime::Result<int>::Failure(Runtime::Error{});
    CHECK(normalized.IsError());
    CHECK(normalized.GetError().code == Runtime::ErrorCode::Unknown);

    const auto void_ok = Runtime::Result<void>::Success();
    CHECK(void_ok.IsOk());

    const auto void_failed = Runtime::Result<void>::Failure(
        Runtime::ErrorCode::Cancelled,
        "cancelled");
    CHECK(void_failed.IsError());
    CHECK(void_failed.GetError().code == Runtime::ErrorCode::Cancelled);
}

void TestCancellation() {
    Runtime::CancellationTokenSource source;
    const auto token = source.Token();

    int callbacks = 0;
    {
        auto registration = token.Register([&callbacks] {
            ++callbacks;
        });
        CHECK(!token.IsCancellationRequested());
        source.Cancel();
        source.Cancel();
        CHECK(token.IsCancellationRequested());
        CHECK(callbacks == 1);
    }

    source.Cancel();
    CHECK(callbacks == 1);

    auto immediate = token.Register([&callbacks] {
        ++callbacks;
    });
    static_cast<void>(immediate);
    CHECK(callbacks == 2);

    Runtime::CancellationTokenSource unregister_source;
    const auto unregister_token = unregister_source.Token();
    int unregistered_calls = 0;
    {
        auto registration = unregister_token.Register(
            [&unregistered_calls] {
                ++unregistered_calls;
            });
        registration.Reset();
    }
    unregister_source.Cancel();
    CHECK(unregistered_calls == 0);
}

void TestSerialExecutor() {
    Runtime::SerialExecutor executor;
    std::vector<int> order;
    order.reserve(4);

    CHECK(executor.Post([&order] { order.push_back(1); }));
    CHECK(executor.Post([&order] {
        throw std::runtime_error("expected task failure");
    }));
    CHECK(executor.Post([&order] { order.push_back(2); }));
    CHECK(executor.Post([&order] { order.push_back(3); }));
    executor.FinishAndJoin();

    CHECK(order == std::vector<int>({ 1, 2, 3 }));
    CHECK(!executor.Post([] {}));
    executor.FinishAndJoin();
}

void TestBoundedTaskPool() {
    bool invalid_workers = false;
    try {
        Runtime::BoundedTaskPool invalid(0, 1);
    } catch (const std::invalid_argument&) {
        invalid_workers = true;
    }
    CHECK(invalid_workers);

    bool invalid_capacity = false;
    try {
        Runtime::BoundedTaskPool invalid(1, 0);
    } catch (const std::invalid_argument&) {
        invalid_capacity = true;
    }
    CHECK(invalid_capacity);

    Runtime::BoundedTaskPool pool(1, 1);
    CHECK(pool.WorkerCount() == 1);
    CHECK(pool.QueueCapacity() == 1);

    std::mutex mutex;
    std::condition_variable condition;
    bool started = false;
    bool release = false;
    int completed = 0;

    CHECK(pool.Post([&] {
        std::unique_lock lock(mutex);
        started = true;
        condition.notify_all();
        condition.wait(lock, [&release] {
            return release;
        });
    }));

    {
        std::unique_lock lock(mutex);
        condition.wait(lock, [&started] {
            return started;
        });
    }

    CHECK(pool.Post([&] {
        std::lock_guard lock(mutex);
        ++completed;
    }));
    CHECK(!pool.Post([] {}));
    CHECK(pool.PendingCount() == 1);

    {
        std::lock_guard lock(mutex);
        release = true;
    }
    condition.notify_all();
    pool.FinishAndJoin();
    CHECK(completed == 1);
    CHECK(!pool.Post([] {}));

    Runtime::BoundedTaskPool exception_pool(1, 2);
    int after_exception = 0;
    CHECK(exception_pool.Post([] {
        throw std::runtime_error("expected pool failure");
    }));
    CHECK(exception_pool.Post([&after_exception] {
        ++after_exception;
    }));
    exception_pool.FinishAndJoin();
    CHECK(after_exception == 1);
}

void TestTaskLifetime() {
    Runtime::TaskLifetime lifetime;
    {
        auto lease = lifetime.TryAcquire();
        CHECK(lease.has_value());
        CHECK(lifetime.ActiveCount() == 1);
        lease->Reset();
        CHECK(lifetime.ActiveCount() == 0);
    }

    int runs = 0;
    auto bound = lifetime.Bind([&runs] {
        ++runs;
    });
    bound();
    CHECK(runs == 1);
    CHECK(lifetime.ActiveCount() == 0);

    int cancelled_runs = 0;
    auto cancelled_bound = lifetime.Bind([&cancelled_runs] {
        ++cancelled_runs;
    });
    lifetime.Cancel();
    CHECK(lifetime.Token().IsCancellationRequested());
    cancelled_bound();
    CHECK(cancelled_runs == 0);
    CHECK(!lifetime.TryAcquire().has_value());
    lifetime.WaitForIdle();
    CHECK(lifetime.ActiveCount() == 0);
}

} // namespace

int main() {
    TestErrorAndResult();
    TestCancellation();
    TestSerialExecutor();
    TestBoundedTaskPool();
    TestTaskLifetime();

    if (_failures == 0) {
        std::cout << "PASS " << _checks << " checks\n";
        return 0;
    }

    std::cerr << "FAILED " << _failures << " of " << _checks << " checks\n";
    return 1;
}
