// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cstdint>
#include <functional>
#include <memory>

namespace micatune::runtime {

namespace detail {
struct CancellationState;
}

class CancellationRegistration {
public:
    CancellationRegistration() noexcept = default;
    ~CancellationRegistration();

    CancellationRegistration(const CancellationRegistration&) = delete;
    CancellationRegistration& operator=(const CancellationRegistration&) = delete;

    CancellationRegistration(CancellationRegistration&& other) noexcept;
    CancellationRegistration& operator=(CancellationRegistration&& other) noexcept;

    void Reset() noexcept;

private:
    friend class CancellationToken;

    CancellationRegistration(
        std::shared_ptr<detail::CancellationState> state,
        std::uint64_t id) noexcept;

    std::shared_ptr<detail::CancellationState> _state;
    std::uint64_t _id = 0;
};

class CancellationToken {
public:
    CancellationToken() noexcept = default;

    [[nodiscard]] bool IsCancellationRequested() const noexcept;

    [[nodiscard]] CancellationRegistration Register(
        std::function<void()> callback) const;

private:
    friend class CancellationTokenSource;

    explicit CancellationToken(
        std::shared_ptr<detail::CancellationState> state) noexcept;

    std::shared_ptr<detail::CancellationState> _state;
};

class CancellationTokenSource {
public:
    CancellationTokenSource();

    CancellationTokenSource(const CancellationTokenSource&) = delete;
    CancellationTokenSource& operator=(const CancellationTokenSource&) = delete;
    CancellationTokenSource(CancellationTokenSource&&) noexcept = default;
    CancellationTokenSource& operator=(CancellationTokenSource&&) noexcept = default;

    [[nodiscard]] CancellationToken Token() const noexcept;
    [[nodiscard]] bool IsCancellationRequested() const noexcept;
    void Cancel() noexcept;

private:
    std::shared_ptr<detail::CancellationState> _state;
};

} // namespace micatune::runtime
