// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cstddef>
#include <deque>
#include <stdexcept>
#include <string>

#include "micatune/playback/types.h"

namespace MicaTune::Engine::Core::Tests {

class SequenceRandom final : public micatune::playback::IRandomSource {
public:
    void Enqueue(std::initializer_list<std::size_t> values) {
        for (const auto value : values) {
            _values.push_back(value);
        }
    }

    std::size_t NextIndex(std::size_t upper_bound) override {
        if (upper_bound == 0) {
            throw std::out_of_range(
                "Random upper bound must be greater than zero.");
        }

        if (_values.empty()) {
            throw std::runtime_error(
                "No deterministic random value remains.");
        }

        const auto value = _values.front();
        _values.pop_front();
        if (value >= upper_bound) {
            throw std::runtime_error(
                "Deterministic random value is outside the requested range.");
        }

        return value;
    }

    [[nodiscard]] std::size_t RemainingCount() const noexcept {
        return _values.size();
    }

private:
    std::deque<std::size_t> _values;
};

} // namespace MicaTune::Engine::Core::Tests
