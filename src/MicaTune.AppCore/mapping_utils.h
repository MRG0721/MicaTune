// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace micatune::appcore::detail {

inline char AsciiLowerChar(char value) noexcept {
    return value >= 'A' && value <= 'Z'
        ? static_cast<char>(value - 'A' + 'a')
        : value;
}

inline std::string AsciiLower(std::string_view value) {
    std::string result;
    result.reserve(value.size());
    for (const auto character : value) {
        result.push_back(AsciiLowerChar(character));
    }
    return result;
}

inline bool EqualsAsciiIgnoreCase(
    std::string_view left,
    std::string_view right) noexcept {
    if (left.size() != right.size()) {
        return false;
    }

    for (std::size_t index = 0; index < left.size(); ++index) {
        if (AsciiLowerChar(left[index]) != AsciiLowerChar(right[index])) {
            return false;
        }
    }
    return true;
}

inline std::string_view TrimAsciiWhitespace(
    std::string_view value) noexcept {
    while (!value.empty()
        && (value.front() == ' '
            || value.front() == '\t'
            || value.front() == '\r'
            || value.front() == '\n')) {
        value.remove_prefix(1);
    }

    while (!value.empty()
        && (value.back() == ' '
            || value.back() == '\t'
            || value.back() == '\r'
            || value.back() == '\n')) {
        value.remove_suffix(1);
    }
    return value;
}

inline bool ParseUInt64(
    std::string_view value,
    std::uint64_t& result) noexcept {
    if (value.empty()) {
        return false;
    }

    std::uint64_t parsed = 0;
    const auto conversion = std::from_chars(
        value.data(),
        value.data() + value.size(),
        parsed,
        10);
    if (conversion.ec != std::errc{}
        || conversion.ptr != value.data() + value.size()) {
        return false;
    }

    result = parsed;
    return true;
}

inline bool ParseNonNegativeInt32(
    std::string_view value,
    std::int32_t& result) noexcept {
    if (value.empty()) {
        return false;
    }

    std::int32_t parsed = 0;
    const auto conversion = std::from_chars(
        value.data(),
        value.data() + value.size(),
        parsed,
        10);
    if (conversion.ec != std::errc{}
        || conversion.ptr != value.data() + value.size()
        || parsed < 0) {
        return false;
    }

    result = parsed;
    return true;
}

inline bool ParseFiniteDouble(
    std::string_view value,
    double& result) noexcept {
    value = TrimAsciiWhitespace(value);
    if (value.empty()) {
        return false;
    }

    if (value.front() == '+') {
        value.remove_prefix(1);
        if (value.empty()
            || value.front() == '+'
            || value.front() == '-') {
            return false;
        }
    }

    double parsed = 0.0;
    const auto conversion = std::from_chars(
        value.data(),
        value.data() + value.size(),
        parsed,
        std::chars_format::general);
    if (conversion.ec != std::errc{}
        || conversion.ptr != value.data() + value.size()
        || !std::isfinite(parsed)) {
        return false;
    }

    result = parsed;
    return true;
}

inline std::string FormatDouble(double value) {
    if (value == 0.0) {
        return "0";
    }

    char buffer[64] = {};
    const auto conversion = std::to_chars(
        buffer,
        buffer + sizeof(buffer),
        value,
        std::chars_format::general);
    if (conversion.ec != std::errc{}) {
        return "0";
    }

    std::string result(buffer, conversion.ptr);
    for (auto& character : result) {
        if (character == 'e') {
            character = 'E';
        }
    }
    return result;
}

inline bool IsHexDigit(char value) noexcept {
    return (value >= '0' && value <= '9')
        || (value >= 'a' && value <= 'f')
        || (value >= 'A' && value <= 'F');
}

inline std::optional<std::string> NormalizeHex(
    std::string_view value) {
    auto text = TrimAsciiWhitespace(value);
    while (!text.empty() && text.front() == '#') {
        text.remove_prefix(1);
    }

    if (text.size() != 6) {
        return std::nullopt;
    }

    std::string result = "#";
    result.reserve(7);
    for (const auto character : text) {
        if (!IsHexDigit(character)) {
            return std::nullopt;
        }

        result.push_back(
            character >= 'a' && character <= 'f'
                ? static_cast<char>(character - 'a' + 'A')
                : character);
    }
    return result;
}

inline std::string PathToUtf8(
    const std::filesystem::path& path) {
    const auto value = path.u8string();
    return std::string(
        reinterpret_cast<const char*>(value.data()),
        value.size());
}

inline bool TryPathFromUtf8(
    std::string_view value,
    std::filesystem::path& path) {
    try {
        const auto* begin =
            reinterpret_cast<const char8_t*>(value.data());
        path = std::filesystem::path(
            std::u8string(begin, begin + value.size()));
        return true;
    } catch (...) {
        return false;
    }
}

template <typename Diagnostics>
std::string DescribeDiagnostics(const Diagnostics& diagnostics) {
    if (diagnostics.empty()) {
        return "Unknown configuration error.";
    }

    std::string result;
    for (const auto& diagnostic : diagnostics) {
        if (!result.empty()) {
            result.append("; ");
        }

        result.append("code ");
        result.append(std::to_string(
            static_cast<std::uint16_t>(diagnostic.code)));
        result.append(" at ");
        result.append(std::to_string(diagnostic.span.line));
        result.push_back(':');
        result.append(std::to_string(diagnostic.span.column));
        result.append(": ");
        result.append(diagnostic.message);
    }
    return result;
}

} // namespace micatune::appcore::detail
