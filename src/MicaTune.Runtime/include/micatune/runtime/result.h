// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <optional>
#include <type_traits>
#include <utility>
#include <variant>

#include "micatune/runtime/error.h"

namespace micatune::runtime {

namespace detail {

inline Error NormalizeFailure(Error error) {
    if (error.IsError()) {
        return error;
    }

    return Error::Make(
        ErrorCode::Unknown,
        "A failure result requires a non-success error code.");
}

} // namespace detail

template <typename T>
class Result {
    static_assert(
        !std::is_reference_v<T>,
        "Result<T> stores values and does not support reference types.");

public:
    Result(T value)
        : _storage(std::move(value)) {}

    Result(Error error)
        : _storage(detail::NormalizeFailure(std::move(error))) {}

    [[nodiscard]] static Result Success(T value) {
        return Result(std::move(value));
    }

    [[nodiscard]] static Result Failure(Error error) {
        return Result(detail::NormalizeFailure(std::move(error)));
    }

    [[nodiscard]] static Result Failure(
        ErrorCode code,
        std::string message) {
        return Failure(Error::Make(code, std::move(message)));
    }

    [[nodiscard]] bool IsOk() const noexcept {
        return std::holds_alternative<T>(_storage);
    }

    [[nodiscard]] bool IsError() const noexcept {
        return !IsOk();
    }

    explicit operator bool() const noexcept {
        return IsOk();
    }

    [[nodiscard]] T& Value() & {
        return std::get<T>(_storage);
    }

    [[nodiscard]] const T& Value() const & {
        return std::get<T>(_storage);
    }

    [[nodiscard]] T&& Value() && {
        return std::get<T>(std::move(_storage));
    }

    [[nodiscard]] Error& GetError() & {
        return std::get<Error>(_storage);
    }

    [[nodiscard]] const Error& GetError() const & {
        return std::get<Error>(_storage);
    }

    [[nodiscard]] Error&& GetError() && {
        return std::get<Error>(std::move(_storage));
    }

private:
    std::variant<T, Error> _storage;
};

template <>
class Result<void> {
public:
    Result() = default;

    Result(Error error)
        : _error(detail::NormalizeFailure(std::move(error))) {}

    [[nodiscard]] static Result Success() {
        return {};
    }

    [[nodiscard]] static Result Failure(Error error) {
        return Result(detail::NormalizeFailure(std::move(error)));
    }

    [[nodiscard]] static Result Failure(
        ErrorCode code,
        std::string message) {
        return Failure(Error::Make(code, std::move(message)));
    }

    [[nodiscard]] bool IsOk() const noexcept {
        return !_error.has_value();
    }

    [[nodiscard]] bool IsError() const noexcept {
        return _error.has_value();
    }

    explicit operator bool() const noexcept {
        return IsOk();
    }

    [[nodiscard]] Error& GetError() & {
        return *_error;
    }

    [[nodiscard]] const Error& GetError() const & {
        return *_error;
    }

    [[nodiscard]] Error&& GetError() && {
        return std::move(*_error);
    }

private:
    std::optional<Error> _error;
};

} // namespace micatune::runtime
