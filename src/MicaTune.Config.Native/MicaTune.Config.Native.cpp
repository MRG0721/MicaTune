// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "MicaTune.Config.Native.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <new>
#include <string>
#include <string_view>
#include <utility>

import micatune.config;

struct MtConfigDocument
{
    micatune::config::ConfigDocument value;
};

struct MtConfigParseResult
{
    micatune::config::ParseResult value;
};

struct MtConfigSerializeResult
{
    micatune::config::SerializeResult value;
};

namespace
{
    constexpr std::uint32_t kAbiVersion = 1;
    namespace cfg = micatune::config;

    void InitializeStatus(MtConfigStatus* status) noexcept
    {
        if (status == nullptr)
        {
            return;
        }

        std::memset(status, 0, sizeof(*status));
        status->struct_size = sizeof(*status);
        status->abi_version = kAbiVersion;
        status->code = MT_CONFIG_OK;
    }

    void SetStatus(
        MtConfigStatus* status,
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

    MtConfigStringView ToView(const std::string& value) noexcept
    {
        return {
            reinterpret_cast<const std::uint8_t*>(value.data()),
            static_cast<std::uint64_t>(value.size())
        };
    }

    MtConfigSourceSpan ToView(const cfg::SourceSpan& span) noexcept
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
        MtConfigDiagnosticView& target,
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
        MtConfigDiagnosticView* outDiagnostic,
        MtConfigStatus* outStatus)
    {
        InitializeStatus(outStatus);
        if (result == nullptr || outDiagnostic == nullptr)
        {
            SetStatus(
                outStatus,
                MT_CONFIG_INVALID_ARGUMENT,
                "result and out_diagnostic are required.");
            return MT_CONFIG_INVALID_ARGUMENT;
        }

        if (index >= result->value.diagnostics.size())
        {
            SetStatus(
                outStatus,
                MT_CONFIG_INDEX_OUT_OF_RANGE,
                "Diagnostic index is out of range.");
            return MT_CONFIG_INDEX_OUT_OF_RANGE;
        }

        FillDiagnostic(
            *outDiagnostic,
            result->value.diagnostics[static_cast<std::size_t>(index)]);
        return MT_CONFIG_OK;
    }
}

extern "C"
{
    std::uint32_t mt_config_abi_version(void)
    {
        return kAbiVersion;
    }

    std::int32_t mt_config_parse_utf8(
        const std::uint8_t* data,
        std::uint64_t size,
        MtConfigParseResult** out_result,
        MtConfigStatus* out_status)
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
                MT_CONFIG_INVALID_ARGUMENT,
                "data, size, and out_result must describe a valid UTF-8 buffer.");
            return MT_CONFIG_INVALID_ARGUMENT;
        }

        try
        {
            const auto input = size == 0
                ? std::string_view{}
                : std::string_view(
                    reinterpret_cast<const char*>(data),
                    static_cast<std::size_t>(size));
            auto* result = new MtConfigParseResult{
                cfg::Parse(input)
            };
            *out_result = result;
            return MT_CONFIG_OK;
        }
        catch (const std::bad_alloc&)
        {
            SetStatus(
                out_status,
                MT_CONFIG_OUT_OF_MEMORY,
                "Unable to allocate the parse result.");
            return MT_CONFIG_OUT_OF_MEMORY;
        }
        catch (...)
        {
            SetStatus(
                out_status,
                MT_CONFIG_UNEXPECTED,
                "Unexpected native configuration error while parsing.");
            return MT_CONFIG_UNEXPECTED;
        }
    }

    void mt_config_parse_result_destroy(MtConfigParseResult* result)
    {
        delete result;
    }

    std::int32_t mt_config_parse_result_is_valid(
        const MtConfigParseResult* result)
    {
        return result != nullptr && result->value.Ok() ? 1 : 0;
    }

    std::uint32_t mt_config_parse_result_version(
        const MtConfigParseResult* result)
    {
        return result == nullptr ? 0 : result->value.document.version;
    }

    std::uint64_t mt_config_parse_result_command_count(
        const MtConfigParseResult* result)
    {
        return result == nullptr
            ? 0
            : static_cast<std::uint64_t>(
                result->value.document.commands.size());
    }

    std::uint64_t mt_config_parse_result_diagnostic_count(
        const MtConfigParseResult* result)
    {
        return result == nullptr
            ? 0
            : static_cast<std::uint64_t>(
                result->value.diagnostics.size());
    }

    std::int32_t mt_config_parse_result_get_command(
        const MtConfigParseResult* result,
        std::uint64_t index,
        MtConfigCommandView* out_command,
        MtConfigStatus* out_status)
    {
        InitializeStatus(out_status);
        if (result == nullptr || out_command == nullptr)
        {
            SetStatus(
                out_status,
                MT_CONFIG_INVALID_ARGUMENT,
                "result and out_command are required.");
            return MT_CONFIG_INVALID_ARGUMENT;
        }

        if (index >= result->value.document.commands.size())
        {
            SetStatus(
                out_status,
                MT_CONFIG_INDEX_OUT_OF_RANGE,
                "Command index is out of range.");
            return MT_CONFIG_INDEX_OUT_OF_RANGE;
        }

        const auto& source =
            result->value.document.commands[static_cast<std::size_t>(index)];
        out_command->name = ToView(source.name);
        out_command->span = ToView(source.span);
        out_command->argument_count =
            static_cast<std::uint64_t>(source.arguments.size());
        return MT_CONFIG_OK;
    }

    std::int32_t mt_config_parse_result_get_argument(
        const MtConfigParseResult* result,
        std::uint64_t command_index,
        std::uint64_t argument_index,
        MtConfigArgumentView* out_argument,
        MtConfigStatus* out_status)
    {
        InitializeStatus(out_status);
        if (result == nullptr || out_argument == nullptr)
        {
            SetStatus(
                out_status,
                MT_CONFIG_INVALID_ARGUMENT,
                "result and out_argument are required.");
            return MT_CONFIG_INVALID_ARGUMENT;
        }

        if (command_index >= result->value.document.commands.size())
        {
            SetStatus(
                out_status,
                MT_CONFIG_INDEX_OUT_OF_RANGE,
                "Command index is out of range.");
            return MT_CONFIG_INDEX_OUT_OF_RANGE;
        }

        const auto& command =
            result->value.document.commands[
                static_cast<std::size_t>(command_index)];
        if (argument_index >= command.arguments.size())
        {
            SetStatus(
                out_status,
                MT_CONFIG_INDEX_OUT_OF_RANGE,
                "Argument index is out of range.");
            return MT_CONFIG_INDEX_OUT_OF_RANGE;
        }

        const auto& source =
            command.arguments[static_cast<std::size_t>(argument_index)];
        out_argument->value = ToView(source.value);
        out_argument->span = ToView(source.span);
        out_argument->quoted = source.quoted ? 1U : 0U;
        out_argument->reserved = 0;
        return MT_CONFIG_OK;
    }

    std::int32_t mt_config_parse_result_get_diagnostic(
        const MtConfigParseResult* result,
        std::uint64_t index,
        MtConfigDiagnosticView* out_diagnostic,
        MtConfigStatus* out_status)
    {
        return GetDiagnostic(
            result,
            index,
            out_diagnostic,
            out_status);
    }

    std::int32_t mt_config_document_create(
        std::uint32_t version,
        MtConfigDocument** out_document,
        MtConfigStatus* out_status)
    {
        InitializeStatus(out_status);
        if (out_document == nullptr)
        {
            SetStatus(
                out_status,
                MT_CONFIG_INVALID_ARGUMENT,
                "out_document is required.");
            return MT_CONFIG_INVALID_ARGUMENT;
        }

        *out_document = nullptr;
        try
        {
            auto* document = new MtConfigDocument{
                cfg::ConfigDocument{ version, {} }
            };
            *out_document = document;
            return MT_CONFIG_OK;
        }
        catch (const std::bad_alloc&)
        {
            SetStatus(
                out_status,
                MT_CONFIG_OUT_OF_MEMORY,
                "Unable to allocate a configuration document.");
            return MT_CONFIG_OUT_OF_MEMORY;
        }
        catch (...)
        {
            SetStatus(
                out_status,
                MT_CONFIG_UNEXPECTED,
                "Unexpected native configuration error while creating a document.");
            return MT_CONFIG_UNEXPECTED;
        }
    }

    void mt_config_document_destroy(MtConfigDocument* document)
    {
        delete document;
    }

    std::int32_t mt_config_document_add_command(
        MtConfigDocument* document,
        const std::uint8_t* command_name_utf8,
        std::uint64_t command_name_length,
        std::uint64_t* out_command_index,
        MtConfigStatus* out_status)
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
                MT_CONFIG_INVALID_ARGUMENT,
                "document, command name, and out_command_index are required.");
            return MT_CONFIG_INVALID_ARGUMENT;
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
            return MT_CONFIG_OK;
        }
        catch (const std::bad_alloc&)
        {
            SetStatus(
                out_status,
                MT_CONFIG_OUT_OF_MEMORY,
                "Unable to allocate a configuration command.");
            return MT_CONFIG_OUT_OF_MEMORY;
        }
        catch (...)
        {
            SetStatus(
                out_status,
                MT_CONFIG_UNEXPECTED,
                "Unexpected native configuration error while adding a command.");
            return MT_CONFIG_UNEXPECTED;
        }
    }

    std::int32_t mt_config_document_add_argument(
        MtConfigDocument* document,
        std::uint64_t command_index,
        const std::uint8_t* value_utf8,
        std::uint64_t value_length,
        std::uint32_t quoted,
        std::uint64_t* out_argument_index,
        MtConfigStatus* out_status)
    {
        InitializeStatus(out_status);
        if (document == nullptr
            || out_argument_index == nullptr
            || !ValidateInputBuffer(value_utf8, value_length)
            || !CanUseAsStringLength(value_length))
        {
            SetStatus(
                out_status,
                MT_CONFIG_INVALID_ARGUMENT,
                "document, value, and out_argument_index are required.");
            return MT_CONFIG_INVALID_ARGUMENT;
        }

        if (command_index >= document->value.commands.size())
        {
            SetStatus(
                out_status,
                MT_CONFIG_INDEX_OUT_OF_RANGE,
                "Command index is out of range.");
            return MT_CONFIG_INDEX_OUT_OF_RANGE;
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
            return MT_CONFIG_OK;
        }
        catch (const std::bad_alloc&)
        {
            SetStatus(
                out_status,
                MT_CONFIG_OUT_OF_MEMORY,
                "Unable to allocate a configuration argument.");
            return MT_CONFIG_OUT_OF_MEMORY;
        }
        catch (...)
        {
            SetStatus(
                out_status,
                MT_CONFIG_UNEXPECTED,
                "Unexpected native configuration error while adding an argument.");
            return MT_CONFIG_UNEXPECTED;
        }
    }

    std::int32_t mt_config_serialize_utf8(
        const MtConfigDocument* document,
        MtConfigSerializeResult** out_result,
        MtConfigStatus* out_status)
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
                MT_CONFIG_INVALID_ARGUMENT,
                "document and out_result are required.");
            return MT_CONFIG_INVALID_ARGUMENT;
        }

        try
        {
            auto* result = new MtConfigSerializeResult{
                cfg::Serialize(document->value)
            };
            *out_result = result;
            return MT_CONFIG_OK;
        }
        catch (const std::bad_alloc&)
        {
            SetStatus(
                out_status,
                MT_CONFIG_OUT_OF_MEMORY,
                "Unable to allocate the serialization result.");
            return MT_CONFIG_OUT_OF_MEMORY;
        }
        catch (...)
        {
            SetStatus(
                out_status,
                MT_CONFIG_UNEXPECTED,
                "Unexpected native configuration error while serializing.");
            return MT_CONFIG_UNEXPECTED;
        }
    }

    void mt_config_serialize_result_destroy(MtConfigSerializeResult* result)
    {
        delete result;
    }

    std::int32_t mt_config_serialize_result_is_valid(
        const MtConfigSerializeResult* result)
    {
        return result != nullptr && result->value.Ok() ? 1 : 0;
    }

    std::uint64_t mt_config_serialize_result_diagnostic_count(
        const MtConfigSerializeResult* result)
    {
        return result == nullptr
            ? 0
            : static_cast<std::uint64_t>(
                result->value.diagnostics.size());
    }

    std::int32_t mt_config_serialize_result_get_text(
        const MtConfigSerializeResult* result,
        MtConfigStringView* out_text,
        MtConfigStatus* out_status)
    {
        InitializeStatus(out_status);
        if (result == nullptr || out_text == nullptr)
        {
            SetStatus(
                out_status,
                MT_CONFIG_INVALID_ARGUMENT,
                "result and out_text are required.");
            return MT_CONFIG_INVALID_ARGUMENT;
        }

        *out_text = ToView(result->value.text);
        return MT_CONFIG_OK;
    }

    std::int32_t mt_config_serialize_result_get_diagnostic(
        const MtConfigSerializeResult* result,
        std::uint64_t index,
        MtConfigDiagnosticView* out_diagnostic,
        MtConfigStatus* out_status)
    {
        return GetDiagnostic(
            result,
            index,
            out_diagnostic,
            out_status);
    }
}
