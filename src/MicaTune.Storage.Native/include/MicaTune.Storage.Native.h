// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#ifndef MICATUNE_STORAGE_NATIVE_H
#define MICATUNE_STORAGE_NATIVE_H

#include <stdint.h>

#if defined(_WIN32) && defined(MT_STORAGE_BUILD_DLL)
#define MT_STORAGE_API __declspec(dllexport)
#elif defined(_WIN32)
#define MT_STORAGE_API __declspec(dllimport)
#else
#define MT_STORAGE_API
#endif

#ifdef __cplusplus
extern "C"
{
#endif

    enum MtStorageErrorCode
    {
        MT_STORAGE_OK = 0,
        MT_STORAGE_INVALID_ARGUMENT = 1,
        MT_STORAGE_INVALID_UTF8_PATH = 2,
        MT_STORAGE_PATH_TOO_LONG = 3,
        MT_STORAGE_OPEN_READ_FAILED = 4,
        MT_STORAGE_READ_FAILED = 5,
        MT_STORAGE_OUT_OF_MEMORY = 6,
        MT_STORAGE_FILE_TOO_LARGE = 7,
        MT_STORAGE_CREATE_TEMP_FAILED = 8,
        MT_STORAGE_WRITE_FAILED = 9,
        MT_STORAGE_FLUSH_FAILED = 10,
        MT_STORAGE_CLOSE_FAILED = 11,
        MT_STORAGE_REPLACE_FAILED = 12,
        MT_STORAGE_DELETE_TEMP_FAILED = 13,
        MT_STORAGE_UNEXPECTED = 14
    };

    typedef struct MtStorageResult
    {
        uint32_t struct_size;
        uint32_t abi_version;
        int32_t code;
        uint32_t win32_error;
        char message[256];
    } MtStorageResult;

    MT_STORAGE_API uint32_t mt_storage_abi_version(void);

    MT_STORAGE_API int32_t mt_storage_read_all_utf8(
        const uint8_t* path_utf8,
        uint64_t path_length,
        uint8_t** out_data,
        uint64_t* out_size,
        MtStorageResult* out_result);

    MT_STORAGE_API void mt_storage_free(void* buffer);

    MT_STORAGE_API int32_t mt_storage_write_atomic_utf8(
        const uint8_t* path_utf8,
        uint64_t path_length,
        const uint8_t* data,
        uint64_t data_size,
        MtStorageResult* out_result);

#ifdef __cplusplus
}
#endif

#endif
