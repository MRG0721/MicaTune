// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <chrono>

namespace micatune::appcore {

class IClock {
public:
    using TimePoint = std::chrono::steady_clock::time_point;

    virtual ~IClock() = default;

    [[nodiscard]] virtual TimePoint Now() const noexcept = 0;
};

class SteadyClock final : public IClock {
public:
    [[nodiscard]] TimePoint Now() const noexcept override {
        return std::chrono::steady_clock::now();
    }
};

} // namespace micatune::appcore
