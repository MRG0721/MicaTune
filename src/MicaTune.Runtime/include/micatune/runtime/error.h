// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <string>
#include <utility>

namespace micatune::runtime {

enum class ErrorCode {
    None,
    InvalidArgument,
    Cancelled,
    Io,
    Parse,
    Validation,
    NotFound,
    Unavailable,
    Unknown
};

struct Error {
    ErrorCode code = ErrorCode::None;
    std::string message;

    [[nodiscard]] bool IsOk() const noexcept {
        return code == ErrorCode::None;
    }

    [[nodiscard]] bool IsError() const noexcept {
        return !IsOk();
    }

    explicit operator bool() const noexcept {
        return IsError();
    }

    [[nodiscard]] static Error Ok() {
        return {};
    }

    [[nodiscard]] static Error Make(
        ErrorCode code,
        std::string message) {
        return Error{code, std::move(message)};
    }
};

} // namespace micatune::runtime
