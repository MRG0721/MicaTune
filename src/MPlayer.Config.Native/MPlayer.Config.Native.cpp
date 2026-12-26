// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "MPlayer.Config.Native.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <new>
#include <string>
#include <string_view>
#include <utility>

import mplayer.config;

struct MpConfigDocument
{
    mplayer::config::ConfigDocument value;
};

struct MpConfigParseResult
{
    mplayer::config::ParseResult value;
};

struct MpConfigSerializeResult
{
    mplayer::config::SerializeResult value;
};

namespace
{
    constexpr std::uint32_t kAbiVersion = 1;
    namespace cfg = mplayer::config;

    void InitializeStatus(MpConfigStatus* status) noexcept
    {
        if (status == nullptr)
        {
            return;
        }

        std::memset(status, 0, sizeof(*status));
        status->struct_size = sizeof(*status);
        status->abi_version = kAbiVersion;
        status->code = MP_CONFIG_OK;
    }

    void SetStatus(
        MpConfigStatus* status,
        std::int32_t code,
        std::string_view message) noexcept
    {
        if (status == nullptr)
        {
            return;
        }

        InitializeStatus(status);
        status->code = code;
        if (!message.empty())
        {
            const auto copyLength = std::min<std::size_t>(
                message.size(),
                sizeof(status->message) - 1);
            std::memcpy(status->message, message.data(), copyLength);
            status->message[copyLength] = '\0';
        }
    }

    bool ValidateInputBuffer(
        const std::uint8_t* data,
        std::uint64_t size) noexcept
    {
        return size == 0 || data != nullptr;
    }

    bool CanUseAsStringLength(std::uint64_t length) noexcept
    {
        return length <= static_cast<std::uint64_t>(
            std::numeric_limits<std::size_t>::max());
    }

    MpConfigStringView ToView(const std::string& value) noexcept
    {
        return {
            reinterpret_cast<const std::uint8_t*>(value.data()),
            static_cast<std::uint64_t>(value.size())
        };
    }

    MpConfigSourceSpan ToView(const cfg::SourceSpan& span) noexcept
    {
        return {
            span.offset,
            span.length,
            span.line,
            span.column,
            0
        };
    }

    void FillDiagnostic(
        MpConfigDiagnosticView& target,
        const cfg::Diagnostic& source) noexcept
    {
        target.code = static_cast<std::int32_t>(source.code);
        target.severity = static_cast<std::int32_t>(source.severity);
        target.span = ToView(source.span);
        target.message = ToView(source.message);
    }

    template <typename TResult>
    std::int32_t GetDiagnostic(
        const TResult* result,
        std::uint64_t index,
        MpConfigDiagnosticView* outDiagnostic,
        MpConfigStatus* outStatus)
    {
        InitializeStatus(outStatus);
        if (result == nullptr || outDiagnostic == nullptr)
        {
            SetStatus(
                outStatus,
                MP_CONFIG_INVALID_ARGUMENT,
                "result and out_diagnostic are required.");
            return MP_CONFIG_INVALID_ARGUMENT;
        }

        if (index >= result->value.diagnostics.size())
        {
            SetStatus(
                outStatus,
                MP_CONFIG_INDEX_OUT_OF_RANGE,
                "Diagnostic index is out of range.");
            return MP_CONFIG_INDEX_OUT_OF_RANGE;
        }

        FillDiagnostic(
            *outDiagnostic,
            result->value.diagnostics[static_cast<std::size_t>(index)]);
        return MP_CONFIG_OK;
    }
}

extern "C"
{
    std::uint32_t mp_config_abi_version(void)
    {
        return kAbiVersion;
    }

    std::int32_t mp_config_parse_utf8(
        const std::uint8_t* data,
        std::uint64_t size,
        MpConfigParseResult** out_result,
        MpConfigStatus* out_status)
    {
        InitializeStatus(out_status);
        if (out_result != nullptr)
        {
            *out_result = nullptr;
        }

        if (out_result == nullptr
            || !ValidateInputBuffer(data, size)
            || !CanUseAsStringLength(size))
        {
            SetStatus(
                out_status,
                MP_CONFIG_INVALID_ARGUMENT,
                "data, size, and out_result must describe a valid UTF-8 buffer.");
            return MP_CONFIG_INVALID_ARGUMENT;
        }

        try
        {
            const auto input = size == 0
                ? std::string_view{}
                : std::string_view(
                    reinterpret_cast<const char*>(data),
                    static_cast<std::size_t>(size));
            auto* result = new MpConfigParseResult{
                cfg::Parse(input)
            };
            *out_result = result;
            return MP_CONFIG_OK;
        }
        catch (const std::bad_alloc&)
        {
            SetStatus(
                out_status,
                MP_CONFIG_OUT_OF_MEMORY,
                "Unable to allocate the parse result.");
            return MP_CONFIG_OUT_OF_MEMORY;
        }
        catch (...)
        {
            SetStatus(
                out_status,
                MP_CONFIG_UNEXPECTED,
                "Unexpected native configuration error while parsing.");
            return MP_CONFIG_UNEXPECTED;
        }
    }

    void mp_config_parse_result_destroy(MpConfigParseResult* result)
    {
        delete result;
    }

    std::int32_t mp_config_parse_result_is_valid(
        const MpConfigParseResult* result)
    {
        return result != nullptr && result->value.Ok() ? 1 : 0;
    }

    std::uint32_t mp_config_parse_result_version(
        const MpConfigParseResult* result)
    {
        return result == nullptr ? 0 : result->value.document.version;
    }

    std::uint64_t mp_config_parse_result_command_count(
        const MpConfigParseResult* result)
    {
        return result == nullptr
            ? 0
            : static_cast<std::uint64_t>(
                result->value.document.commands.size());
    }

    std::uint64_t mp_config_parse_result_diagnostic_count(
        const MpConfigParseResult* result)
    {
        return result == nullptr
            ? 0
            : static_cast<std::uint64_t>(
                result->value.diagnostics.size());
    }

    std::int32_t mp_config_parse_result_get_command(
        const MpConfigParseResult* result,
        std::uint64_t index,
        MpConfigCommandView* out_command,
        MpConfigStatus* out_status)
    {
        InitializeStatus(out_status);
        if (result == nullptr || out_command == nullptr)
        {
            SetStatus(
                out_status,
                MP_CONFIG_INVALID_ARGUMENT,
                "result and out_command are required.");
            return MP_CONFIG_INVALID_ARGUMENT;
        }

        if (index >= result->value.document.commands.size())
        {
            SetStatus(
                out_status,
                MP_CONFIG_INDEX_OUT_OF_RANGE,
                "Command index is out of range.");
            return MP_CONFIG_INDEX_OUT_OF_RANGE;
        }

        const auto& source =
            result->value.document.commands[static_cast<std::size_t>(index)];
        out_command->name = ToView(source.name);
        out_command->span = ToView(source.span);
        out_command->argument_count =
            static_cast<std::uint64_t>(source.arguments.size());
        return MP_CONFIG_OK;
    }

    std::int32_t mp_config_parse_result_get_argument(
        const MpConfigParseResult* result,
        std::uint64_t command_index,
        std::uint64_t argument_index,
        MpConfigArgumentView* out_argument,
        MpConfigStatus* out_status)
    {
        InitializeStatus(out_status);
        if (result == nullptr || out_argument == nullptr)
        {
            SetStatus(
                out_status,
                MP_CONFIG_INVALID_ARGUMENT,
                "result and out_argument are required.");
            return MP_CONFIG_INVALID_ARGUMENT;
        }

        if (command_index >= result->value.document.commands.size())
        {
            SetStatus(
                out_status,
                MP_CONFIG_INDEX_OUT_OF_RANGE,
                "Command index is out of range.");
            return MP_CONFIG_INDEX_OUT_OF_RANGE;
        }

        const auto& command =
            result->value.document.commands[
                static_cast<std::size_t>(command_index)];
        if (argument_index >= command.arguments.size())
        {
            SetStatus(
                out_status,
                MP_CONFIG_INDEX_OUT_OF_RANGE,
                "Argument index is out of range.");
            return MP_CONFIG_INDEX_OUT_OF_RANGE;
        }

        const auto& source =
            command.arguments[static_cast<std::size_t>(argument_index)];
        out_argument->value = ToView(source.value);
        out_argument->span = ToView(source.span);
        out_argument->quoted = source.quoted ? 1U : 0U;
        out_argument->reserved = 0;
        return MP_CONFIG_OK;
    }

    std::int32_t mp_config_parse_result_get_diagnostic(
        const MpConfigParseResult* result,
        std::uint64_t index,
        MpConfigDiagnosticView* out_diagnostic,
        MpConfigStatus* out_status)
    {
        return GetDiagnostic(
            result,
            index,
            out_diagnostic,
            out_status);
    }

    std::int32_t mp_config_document_create(
        std::uint32_t version,
        MpConfigDocument** out_document,
        MpConfigStatus* out_status)
    {
        InitializeStatus(out_status);
        if (out_document == nullptr)
        {
            SetStatus(
                out_status,
                MP_CONFIG_INVALID_ARGUMENT,
                "out_document is required.");
            return MP_CONFIG_INVALID_ARGUMENT;
        }

        *out_document = nullptr;
        try
        {
            auto* document = new MpConfigDocument{
                cfg::ConfigDocument{ version, {} }
            };
            *out_document = document;
            return MP_CONFIG_OK;
        }
        catch (const std::bad_alloc&)
        {
            SetStatus(
                out_status,
                MP_CONFIG_OUT_OF_MEMORY,
                "Unable to allocate a configuration document.");
            return MP_CONFIG_OUT_OF_MEMORY;
        }
        catch (...)
        {
            SetStatus(
                out_status,
                MP_CONFIG_UNEXPECTED,
                "Unexpected native configuration error while creating a document.");
            return MP_CONFIG_UNEXPECTED;
        }
    }

    void mp_config_document_destroy(MpConfigDocument* document)
    {
        delete document;
    }

    std::int32_t mp_config_document_add_command(
        MpConfigDocument* document,
        const std::uint8_t* command_name_utf8,
        std::uint64_t command_name_length,
        std::uint64_t* out_command_index,
        MpConfigStatus* out_status)
    {
        InitializeStatus(out_status);
        if (document == nullptr
            || out_command_index == nullptr
            || !ValidateInputBuffer(
                command_name_utf8,
                command_name_length)
            || !CanUseAsStringLength(command_name_length))
        {
            SetStatus(
                out_status,
                MP_CONFIG_INVALID_ARGUMENT,
                "document, command name, and out_command_index are required.");
            return MP_CONFIG_INVALID_ARGUMENT;
        }

        try
        {
            cfg::Command command;
            if (command_name_length != 0)
            {
                command.name.assign(
                    reinterpret_cast<const char*>(command_name_utf8),
                    static_cast<std::size_t>(command_name_length));
            }

            *out_command_index =
                static_cast<std::uint64_t>(document->value.commands.size());
            document->value.commands.push_back(std::move(command));
            return MP_CONFIG_OK;
        }
        catch (const std::bad_alloc&)
        {
            SetStatus(
                out_status,
                MP_CONFIG_OUT_OF_MEMORY,
                "Unable to allocate a configuration command.");
            return MP_CONFIG_OUT_OF_MEMORY;
        }
        catch (...)
        {
            SetStatus(
                out_status,
                MP_CONFIG_UNEXPECTED,
                "Unexpected native configuration error while adding a command.");
            return MP_CONFIG_UNEXPECTED;
        }
    }

    std::int32_t mp_config_document_add_argument(
        MpConfigDocument* document,
        std::uint64_t command_index,
        const std::uint8_t* value_utf8,
        std::uint64_t value_length,
        std::uint32_t quoted,
        std::uint64_t* out_argument_index,
        MpConfigStatus* out_status)
    {
        InitializeStatus(out_status);
        if (document == nullptr
            || out_argument_index == nullptr
            || !ValidateInputBuffer(value_utf8, value_length)
            || !CanUseAsStringLength(value_length))
        {
            SetStatus(
                out_status,
                MP_CONFIG_INVALID_ARGUMENT,
                "document, value, and out_argument_index are required.");
            return MP_CONFIG_INVALID_ARGUMENT;
        }

        if (command_index >= document->value.commands.size())
        {
            SetStatus(
                out_status,
                MP_CONFIG_INDEX_OUT_OF_RANGE,
                "Command index is out of range.");
            return MP_CONFIG_INDEX_OUT_OF_RANGE;
        }

        try
        {
            cfg::CommandArgument argument;
            argument.quoted = quoted != 0;
            if (value_length != 0)
            {
                argument.value.assign(
                    reinterpret_cast<const char*>(value_utf8),
                    static_cast<std::size_t>(value_length));
            }

            auto& command =
                document->value.commands[
                    static_cast<std::size_t>(command_index)];
            *out_argument_index =
                static_cast<std::uint64_t>(command.arguments.size());
            command.arguments.push_back(std::move(argument));
            return MP_CONFIG_OK;
        }
        catch (const std::bad_alloc&)
        {
            SetStatus(
                out_status,
                MP_CONFIG_OUT_OF_MEMORY,
                "Unable to allocate a configuration argument.");
            return MP_CONFIG_OUT_OF_MEMORY;
        }
        catch (...)
        {
            SetStatus(
                out_status,
                MP_CONFIG_UNEXPECTED,
                "Unexpected native configuration error while adding an argument.");
            return MP_CONFIG_UNEXPECTED;
        }
    }

    std::int32_t mp_config_serialize_utf8(
        const MpConfigDocument* document,
        MpConfigSerializeResult** out_result,
        MpConfigStatus* out_status)
    {
        InitializeStatus(out_status);
        if (out_result != nullptr)
        {
            *out_result = nullptr;
        }

        if (document == nullptr || out_result == nullptr)
        {
            SetStatus(
                out_status,
                MP_CONFIG_INVALID_ARGUMENT,
                "document and out_result are required.");
            return MP_CONFIG_INVALID_ARGUMENT;
        }

        try
        {
            auto* result = new MpConfigSerializeResult{
                cfg::Serialize(document->value)
            };
            *out_result = result;
            return MP_CONFIG_OK;
        }
        catch (const std::bad_alloc&)
        {
            SetStatus(
                out_status,
                MP_CONFIG_OUT_OF_MEMORY,
                "Unable to allocate the serialization result.");
            return MP_CONFIG_OUT_OF_MEMORY;
        }
        catch (...)
        {
            SetStatus(
                out_status,
                MP_CONFIG_UNEXPECTED,
                "Unexpected native configuration error while serializing.");
            return MP_CONFIG_UNEXPECTED;
        }
    }

    void mp_config_serialize_result_destroy(MpConfigSerializeResult* result)
    {
        delete result;
    }

    std::int32_t mp_config_serialize_result_is_valid(
        const MpConfigSerializeResult* result)
    {
        return result != nullptr && result->value.Ok() ? 1 : 0;
    }

    std::uint64_t mp_config_serialize_result_diagnostic_count(
        const MpConfigSerializeResult* result)
    {
        return result == nullptr
            ? 0
            : static_cast<std::uint64_t>(
                result->value.diagnostics.size());
    }

    std::int32_t mp_config_serialize_result_get_text(
        const MpConfigSerializeResult* result,
        MpConfigStringView* out_text,
        MpConfigStatus* out_status)
    {
        InitializeStatus(out_status);
        if (result == nullptr || out_text == nullptr)
        {
            SetStatus(
                out_status,
                MP_CONFIG_INVALID_ARGUMENT,
                "result and out_text are required.");
            return MP_CONFIG_INVALID_ARGUMENT;
        }

        *out_text = ToView(result->value.text);
        return MP_CONFIG_OK;
    }

    std::int32_t mp_config_serialize_result_get_diagnostic(
        const MpConfigSerializeResult* result,
        std::uint64_t index,
        MpConfigDiagnosticView* out_diagnostic,
        MpConfigStatus* out_status)
    {
        return GetDiagnostic(
            result,
            index,
            out_diagnostic,
            out_status);
    }
}
