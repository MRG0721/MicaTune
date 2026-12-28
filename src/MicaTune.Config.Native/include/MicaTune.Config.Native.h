// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#ifndef MICATUNE_CONFIG_NATIVE_H
#define MICATUNE_CONFIG_NATIVE_H

#include <stdint.h>

#if defined(_WIN32) && defined(MT_CONFIG_BUILD_DLL)
#define MT_CONFIG_API __declspec(dllexport)
#elif defined(_WIN32)
#define MT_CONFIG_API __declspec(dllimport)
#else
#define MT_CONFIG_API
#endif

#ifdef __cplusplus
extern "C"
{
#endif

    enum MtConfigErrorCode
    {
        MT_CONFIG_OK = 0,
        MT_CONFIG_INVALID_ARGUMENT = 1,
        MT_CONFIG_OUT_OF_MEMORY = 2,
        MT_CONFIG_INDEX_OUT_OF_RANGE = 3,
        MT_CONFIG_UNEXPECTED = 4
    };

    typedef struct MtConfigStatus
    {
        uint32_t struct_size;
        uint32_t abi_version;
        int32_t code;
        uint32_t reserved;
        char message[256];
    } MtConfigStatus;

    typedef struct MtConfigStringView
    {
        const uint8_t* data;
        uint64_t length;
    } MtConfigStringView;

    typedef struct MtConfigSourceSpan
    {
        uint64_t offset;
        uint64_t length;
        uint32_t line;
        uint32_t column;
        uint32_t reserved;
    } MtConfigSourceSpan;

    typedef struct MtConfigDiagnosticView
    {
        int32_t code;
        int32_t severity;
        MtConfigSourceSpan span;
        MtConfigStringView message;
    } MtConfigDiagnosticView;

    typedef struct MtConfigCommandView
    {
        MtConfigStringView name;
        MtConfigSourceSpan span;
        uint64_t argument_count;
    } MtConfigCommandView;

    typedef struct MtConfigArgumentView
    {
        MtConfigStringView value;
        MtConfigSourceSpan span;
        uint32_t quoted;
        uint32_t reserved;
    } MtConfigArgumentView;

    typedef struct MtConfigDocument MtConfigDocument;
    typedef struct MtConfigParseResult MtConfigParseResult;
    typedef struct MtConfigSerializeResult MtConfigSerializeResult;

    MT_CONFIG_API uint32_t mt_config_abi_version(void);

    MT_CONFIG_API int32_t mt_config_parse_utf8(
        const uint8_t* data,
        uint64_t size,
        MtConfigParseResult** out_result,
        MtConfigStatus* out_status);

    MT_CONFIG_API void mt_config_parse_result_destroy(
        MtConfigParseResult* result);

    MT_CONFIG_API int32_t mt_config_parse_result_is_valid(
        const MtConfigParseResult* result);

    MT_CONFIG_API uint32_t mt_config_parse_result_version(
        const MtConfigParseResult* result);

    MT_CONFIG_API uint64_t mt_config_parse_result_command_count(
        const MtConfigParseResult* result);

    MT_CONFIG_API uint64_t mt_config_parse_result_diagnostic_count(
        const MtConfigParseResult* result);

    MT_CONFIG_API int32_t mt_config_parse_result_get_command(
        const MtConfigParseResult* result,
        uint64_t index,
        MtConfigCommandView* out_command,
        MtConfigStatus* out_status);

    MT_CONFIG_API int32_t mt_config_parse_result_get_argument(
        const MtConfigParseResult* result,
        uint64_t command_index,
        uint64_t argument_index,
        MtConfigArgumentView* out_argument,
        MtConfigStatus* out_status);

    MT_CONFIG_API int32_t mt_config_parse_result_get_diagnostic(
        const MtConfigParseResult* result,
        uint64_t index,
        MtConfigDiagnosticView* out_diagnostic,
        MtConfigStatus* out_status);

    MT_CONFIG_API int32_t mt_config_document_create(
        uint32_t version,
        MtConfigDocument** out_document,
        MtConfigStatus* out_status);

    MT_CONFIG_API void mt_config_document_destroy(
        MtConfigDocument* document);

    MT_CONFIG_API int32_t mt_config_document_add_command(
        MtConfigDocument* document,
        const uint8_t* command_name_utf8,
        uint64_t command_name_length,
        uint64_t* out_command_index,
        MtConfigStatus* out_status);

    MT_CONFIG_API int32_t mt_config_document_add_argument(
        MtConfigDocument* document,
        uint64_t command_index,
        const uint8_t* value_utf8,
        uint64_t value_length,
        uint32_t quoted,
        uint64_t* out_argument_index,
        MtConfigStatus* out_status);

    MT_CONFIG_API int32_t mt_config_serialize_utf8(
        const MtConfigDocument* document,
        MtConfigSerializeResult** out_result,
        MtConfigStatus* out_status);

    MT_CONFIG_API void mt_config_serialize_result_destroy(
        MtConfigSerializeResult* result);

    MT_CONFIG_API int32_t mt_config_serialize_result_is_valid(
        const MtConfigSerializeResult* result);

    MT_CONFIG_API uint64_t mt_config_serialize_result_diagnostic_count(
        const MtConfigSerializeResult* result);

    MT_CONFIG_API int32_t mt_config_serialize_result_get_text(
        const MtConfigSerializeResult* result,
        MtConfigStringView* out_text,
        MtConfigStatus* out_status);

    MT_CONFIG_API int32_t mt_config_serialize_result_get_diagnostic(
        const MtConfigSerializeResult* result,
        uint64_t index,
        MtConfigDiagnosticView* out_diagnostic,
        MtConfigStatus* out_status);

#ifdef __cplusplus
}
#endif

#endif
