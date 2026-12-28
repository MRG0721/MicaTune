// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#include "MicaTune.Config.Native.h"

#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <string_view>

namespace
{
    int g_checks = 0;
    int g_failures = 0;

    void Check(bool condition, std::string_view expression, int line)
    {
        ++g_checks;
        if (condition)
        {
            return;
        }

        ++g_failures;
        std::cerr << "FAIL line " << line << ": " << expression << '\n';
    }

#define CHECK(expression) Check((expression), #expression, __LINE__)

    std::string ToString(MtConfigStringView view)
    {
        if (view.length == 0)
        {
            return {};
        }

        return std::string(
            reinterpret_cast<const char*>(view.data),
            static_cast<std::size_t>(view.length));
    }

    std::int32_t Parse(
        std::string_view input,
        MtConfigParseResult** result,
        MtConfigStatus* status)
    {
        return mt_config_parse_utf8(
            reinterpret_cast<const std::uint8_t*>(input.data()),
            input.size(),
            result,
            status);
    }

    std::int32_t AddCommand(
        MtConfigDocument* document,
        std::string_view name,
        std::uint64_t* index,
        MtConfigStatus* status)
    {
        return mt_config_document_add_command(
            document,
            reinterpret_cast<const std::uint8_t*>(name.data()),
            name.size(),
            index,
            status);
    }

    std::int32_t AddArgument(
        MtConfigDocument* document,
        std::uint64_t commandIndex,
        std::string_view value,
        bool quoted,
        std::uint64_t* index,
        MtConfigStatus* status)
    {
        return mt_config_document_add_argument(
            document,
            commandIndex,
            reinterpret_cast<const std::uint8_t*>(value.data()),
            value.size(),
            quoted ? 1U : 0U,
            index,
            status);
    }

    void TestValidParse()
    {
        constexpr std::string_view input =
            "version 1\n"
            "repeat_mode All\n"
            "playlist_name \"夜曲\"\n"
            "empty \"\"\n";
        MtConfigParseResult* result = nullptr;
        MtConfigStatus status{};
        CHECK(Parse(input, &result, &status) == MT_CONFIG_OK);
        CHECK(result != nullptr);
        CHECK(status.struct_size == sizeof(MtConfigStatus));
        CHECK(status.abi_version == 1);
        CHECK(mt_config_parse_result_is_valid(result) == 1);
        CHECK(mt_config_parse_result_version(result) == 1);
        CHECK(mt_config_parse_result_command_count(result) == 3);
        CHECK(mt_config_parse_result_diagnostic_count(result) == 0);

        MtConfigCommandView command{};
        CHECK(mt_config_parse_result_get_command(
            result,
            0,
            &command,
            &status) == MT_CONFIG_OK);
        CHECK(ToString(command.name) == "repeat_mode");
        CHECK(command.argument_count == 1);
        CHECK(command.span.line == 2);

        MtConfigArgumentView argument{};
        CHECK(mt_config_parse_result_get_argument(
            result,
            0,
            0,
            &argument,
            &status) == MT_CONFIG_OK);
        CHECK(ToString(argument.value) == "All");
        CHECK(argument.quoted == 0);

        CHECK(mt_config_parse_result_get_command(
            result,
            2,
            &command,
            &status) == MT_CONFIG_OK);
        CHECK(ToString(command.name) == "empty");
        CHECK(command.argument_count == 1);
        CHECK(mt_config_parse_result_get_argument(
            result,
            2,
            0,
            &argument,
            &status) == MT_CONFIG_OK);
        CHECK(ToString(argument.value).empty());
        CHECK(argument.quoted == 1);

        mt_config_parse_result_destroy(result);
    }

    void TestInvalidParseAndDiagnostics()
    {
        constexpr std::string_view input =
            "version 1\n"
            "shuffle\n"
            "name \"unterminated\n";
        MtConfigParseResult* result = nullptr;
        MtConfigStatus status{};
        CHECK(Parse(input, &result, &status) == MT_CONFIG_OK);
        CHECK(result != nullptr);
        CHECK(mt_config_parse_result_is_valid(result) == 0);
        CHECK(mt_config_parse_result_diagnostic_count(result) >= 2);

        MtConfigDiagnosticView diagnostic{};
        CHECK(mt_config_parse_result_get_diagnostic(
            result,
            0,
            &diagnostic,
            &status) == MT_CONFIG_OK);
        CHECK(!ToString(diagnostic.message).empty());

        CHECK(mt_config_parse_result_get_diagnostic(
            result,
            999,
            &diagnostic,
            &status) == MT_CONFIG_INDEX_OUT_OF_RANGE);
        CHECK(status.code == MT_CONFIG_INDEX_OUT_OF_RANGE);

        mt_config_parse_result_destroy(result);
    }

    void TestDocumentBuilderAndSerialize()
    {
        MtConfigDocument* document = nullptr;
        MtConfigStatus status{};
        CHECK(mt_config_document_create(
            1,
            &document,
            &status) == MT_CONFIG_OK);
        CHECK(document != nullptr);

        std::uint64_t commandIndex = 0;
        std::uint64_t argumentIndex = 0;
        CHECK(AddCommand(
            document,
            "Repeat_Mode",
            &commandIndex,
            &status) == MT_CONFIG_OK);
        CHECK(commandIndex == 0);
        CHECK(AddArgument(
            document,
            commandIndex,
            "All",
            false,
            &argumentIndex,
            &status) == MT_CONFIG_OK);

        CHECK(AddCommand(
            document,
            "playlist_name",
            &commandIndex,
            &status) == MT_CONFIG_OK);
        CHECK(commandIndex == 1);
        CHECK(AddArgument(
            document,
            commandIndex,
            "夜曲",
            true,
            &argumentIndex,
            &status) == MT_CONFIG_OK);

        CHECK(AddCommand(
            document,
            "empty",
            &commandIndex,
            &status) == MT_CONFIG_OK);
        CHECK(AddArgument(
            document,
            commandIndex,
            {},
            true,
            &argumentIndex,
            &status) == MT_CONFIG_OK);

        MtConfigSerializeResult* result = nullptr;
        CHECK(mt_config_serialize_utf8(
            document,
            &result,
            &status) == MT_CONFIG_OK);
        CHECK(result != nullptr);
        CHECK(mt_config_serialize_result_is_valid(result) == 1);
        CHECK(mt_config_serialize_result_diagnostic_count(result) == 0);

        MtConfigStringView text{};
        CHECK(mt_config_serialize_result_get_text(
            result,
            &text,
            &status) == MT_CONFIG_OK);
        const auto serialized = ToString(text);
        CHECK(serialized
            == "version 1\n"
               "repeat_mode All\n"
               "playlist_name \"夜曲\"\n"
               "empty \"\"\n");

        MtConfigParseResult* reparsed = nullptr;
        CHECK(Parse(serialized, &reparsed, &status) == MT_CONFIG_OK);
        CHECK(mt_config_parse_result_is_valid(reparsed) == 1);
        CHECK(mt_config_parse_result_command_count(reparsed) == 3);

        mt_config_parse_result_destroy(reparsed);
        mt_config_serialize_result_destroy(result);
        mt_config_document_destroy(document);
    }

    void TestSerializeDiagnostics()
    {
        MtConfigDocument* document = nullptr;
        MtConfigStatus status{};
        CHECK(mt_config_document_create(
            1,
            &document,
            &status) == MT_CONFIG_OK);

        std::uint64_t commandIndex = 0;
        std::uint64_t argumentIndex = 0;
        CHECK(AddCommand(
            document,
            "1bad",
            &commandIndex,
            &status) == MT_CONFIG_OK);
        CHECK(AddArgument(
            document,
            commandIndex,
            "value",
            false,
            &argumentIndex,
            &status) == MT_CONFIG_OK);

        MtConfigSerializeResult* result = nullptr;
        CHECK(mt_config_serialize_utf8(
            document,
            &result,
            &status) == MT_CONFIG_OK);
        CHECK(mt_config_serialize_result_is_valid(result) == 0);
        CHECK(mt_config_serialize_result_diagnostic_count(result) == 1);

        MtConfigStringView text{};
        CHECK(mt_config_serialize_result_get_text(
            result,
            &text,
            &status) == MT_CONFIG_OK);
        CHECK(text.length == 0);

        mt_config_serialize_result_destroy(result);
        mt_config_document_destroy(document);
    }

    void TestInvalidAndOutOfRangeArguments()
    {
        MtConfigStatus status{};
        MtConfigParseResult* parsed = nullptr;
        CHECK(mt_config_parse_utf8(
            nullptr,
            1,
            &parsed,
            &status) == MT_CONFIG_INVALID_ARGUMENT);
        CHECK(parsed == nullptr);
        CHECK(status.code == MT_CONFIG_INVALID_ARGUMENT);

        CHECK(Parse("version 1\n", &parsed, &status) == MT_CONFIG_OK);
        MtConfigCommandView command{};
        CHECK(mt_config_parse_result_get_command(
            parsed,
            99,
            &command,
            &status) == MT_CONFIG_INDEX_OUT_OF_RANGE);
        mt_config_parse_result_destroy(parsed);

        MtConfigDocument* document = nullptr;
        CHECK(mt_config_document_create(
            1,
            &document,
            &status) == MT_CONFIG_OK);
        std::uint64_t index = 0;
        CHECK(AddCommand(
            document,
            "name",
            &index,
            &status) == MT_CONFIG_OK);
        CHECK(AddArgument(
            document,
            99,
            "value",
            false,
            &index,
            &status) == MT_CONFIG_INDEX_OUT_OF_RANGE);
        mt_config_document_destroy(document);
    }
}

int main()
{
    CHECK(mt_config_abi_version() == 1);
    TestValidParse();
    TestInvalidParseAndDiagnostics();
    TestDocumentBuilderAndSerialize();
    TestSerializeDiagnostics();
    TestInvalidAndOutOfRangeArguments();

    if (g_failures == 0)
    {
        std::cout << "PASS " << g_checks << " checks\n";
        return 0;
    }

    std::cerr << "FAILED " << g_failures << " of "
        << g_checks << " checks\n";
    return 1;
}
