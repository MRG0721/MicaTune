// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#ifndef MPLAYER_CONFIG_NATIVE_H
#define MPLAYER_CONFIG_NATIVE_H

#include <stdint.h>

#if defined(_WIN32) && defined(MP_CONFIG_BUILD_DLL)
#define MP_CONFIG_API __declspec(dllexport)
#elif defined(_WIN32)
#define MP_CONFIG_API __declspec(dllimport)
#else
#define MP_CONFIG_API
#endif

#ifdef __cplusplus
extern "C"
{
#endif

    enum MpConfigErrorCode
    {
        MP_CONFIG_OK = 0,
        MP_CONFIG_INVALID_ARGUMENT = 1,
        MP_CONFIG_OUT_OF_MEMORY = 2,
        MP_CONFIG_INDEX_OUT_OF_RANGE = 3,
        MP_CONFIG_UNEXPECTED = 4
    };

    typedef struct MpConfigStatus
    {
        uint32_t struct_size;
        uint32_t abi_version;
        int32_t code;
        uint32_t reserved;
        char message[256];
    } MpConfigStatus;

    typedef struct MpConfigStringView
    {
        const uint8_t* data;
        uint64_t length;
    } MpConfigStringView;

    typedef struct MpConfigSourceSpan
    {
        uint64_t offset;
        uint64_t length;
        uint32_t line;
        uint32_t column;
        uint32_t reserved;
    } MpConfigSourceSpan;

    typedef struct MpConfigDiagnosticView
    {
        int32_t code;
        int32_t severity;
        MpConfigSourceSpan span;
        MpConfigStringView message;
    } MpConfigDiagnosticView;

    typedef struct MpConfigCommandView
    {
        MpConfigStringView name;
        MpConfigSourceSpan span;
        uint64_t argument_count;
    } MpConfigCommandView;

    typedef struct MpConfigArgumentView
    {
        MpConfigStringView value;
        MpConfigSourceSpan span;
        uint32_t quoted;
        uint32_t reserved;
    } MpConfigArgumentView;

    typedef struct MpConfigDocument MpConfigDocument;
    typedef struct MpConfigParseResult MpConfigParseResult;
    typedef struct MpConfigSerializeResult MpConfigSerializeResult;

    MP_CONFIG_API uint32_t mp_config_abi_version(void);

    MP_CONFIG_API int32_t mp_config_parse_utf8(
        const uint8_t* data,
        uint64_t size,
        MpConfigParseResult** out_result,
        MpConfigStatus* out_status);

    MP_CONFIG_API void mp_config_parse_result_destroy(
        MpConfigParseResult* result);

    MP_CONFIG_API int32_t mp_config_parse_result_is_valid(
        const MpConfigParseResult* result);

    MP_CONFIG_API uint32_t mp_config_parse_result_version(
        const MpConfigParseResult* result);

    MP_CONFIG_API uint64_t mp_config_parse_result_command_count(
        const MpConfigParseResult* result);

    MP_CONFIG_API uint64_t mp_config_parse_result_diagnostic_count(
        const MpConfigParseResult* result);

    MP_CONFIG_API int32_t mp_config_parse_result_get_command(
        const MpConfigParseResult* result,
        uint64_t index,
        MpConfigCommandView* out_command,
        MpConfigStatus* out_status);

    MP_CONFIG_API int32_t mp_config_parse_result_get_argument(
        const MpConfigParseResult* result,
        uint64_t command_index,
        uint64_t argument_index,
        MpConfigArgumentView* out_argument,
        MpConfigStatus* out_status);

    MP_CONFIG_API int32_t mp_config_parse_result_get_diagnostic(
        const MpConfigParseResult* result,
        uint64_t index,
        MpConfigDiagnosticView* out_diagnostic,
        MpConfigStatus* out_status);

    MP_CONFIG_API int32_t mp_config_document_create(
        uint32_t version,
        MpConfigDocument** out_document,
        MpConfigStatus* out_status);

    MP_CONFIG_API void mp_config_document_destroy(
        MpConfigDocument* document);

    MP_CONFIG_API int32_t mp_config_document_add_command(
        MpConfigDocument* document,
        const uint8_t* command_name_utf8,
        uint64_t command_name_length,
        uint64_t* out_command_index,
        MpConfigStatus* out_status);

    MP_CONFIG_API int32_t mp_config_document_add_argument(
        MpConfigDocument* document,
        uint64_t command_index,
        const uint8_t* value_utf8,
        uint64_t value_length,
        uint32_t quoted,
        uint64_t* out_argument_index,
        MpConfigStatus* out_status);

    MP_CONFIG_API int32_t mp_config_serialize_utf8(
        const MpConfigDocument* document,
        MpConfigSerializeResult** out_result,
        MpConfigStatus* out_status);

    MP_CONFIG_API void mp_config_serialize_result_destroy(
        MpConfigSerializeResult* result);

    MP_CONFIG_API int32_t mp_config_serialize_result_is_valid(
        const MpConfigSerializeResult* result);

    MP_CONFIG_API uint64_t mp_config_serialize_result_diagnostic_count(
        const MpConfigSerializeResult* result);

    MP_CONFIG_API int32_t mp_config_serialize_result_get_text(
        const MpConfigSerializeResult* result,
        MpConfigStringView* out_text,
        MpConfigStatus* out_status);

    MP_CONFIG_API int32_t mp_config_serialize_result_get_diagnostic(
        const MpConfigSerializeResult* result,
        uint64_t index,
        MpConfigDiagnosticView* out_diagnostic,
        MpConfigStatus* out_status);

#ifdef __cplusplus
}
#endif

#endif
