// Copyright 2026 MRG0721
// SPDX-License-Identifier: Apache-2.0

#ifndef MPLAYER_STORAGE_NATIVE_H
#define MPLAYER_STORAGE_NATIVE_H

#include <stdint.h>

#if defined(_WIN32) && defined(MP_STORAGE_BUILD_DLL)
#define MP_STORAGE_API __declspec(dllexport)
#elif defined(_WIN32)
#define MP_STORAGE_API __declspec(dllimport)
#else
#define MP_STORAGE_API
#endif

#ifdef __cplusplus
extern "C"
{
#endif

    enum MpStorageErrorCode
    {
        MP_STORAGE_OK = 0,
        MP_STORAGE_INVALID_ARGUMENT = 1,
        MP_STORAGE_INVALID_UTF8_PATH = 2,
        MP_STORAGE_PATH_TOO_LONG = 3,
        MP_STORAGE_OPEN_READ_FAILED = 4,
        MP_STORAGE_READ_FAILED = 5,
        MP_STORAGE_OUT_OF_MEMORY = 6,
        MP_STORAGE_FILE_TOO_LARGE = 7,
        MP_STORAGE_CREATE_TEMP_FAILED = 8,
        MP_STORAGE_WRITE_FAILED = 9,
        MP_STORAGE_FLUSH_FAILED = 10,
        MP_STORAGE_CLOSE_FAILED = 11,
        MP_STORAGE_REPLACE_FAILED = 12,
        MP_STORAGE_DELETE_TEMP_FAILED = 13,
        MP_STORAGE_UNEXPECTED = 14
    };

    typedef struct MpStorageResult
    {
        uint32_t struct_size;
        uint32_t abi_version;
        int32_t code;
        uint32_t win32_error;
        char message[256];
    } MpStorageResult;

    MP_STORAGE_API uint32_t mp_storage_abi_version(void);

    MP_STORAGE_API int32_t mp_storage_read_all_utf8(
        const uint8_t* path_utf8,
        uint64_t path_length,
        uint8_t** out_data,
        uint64_t* out_size,
        MpStorageResult* out_result);

    MP_STORAGE_API void mp_storage_free(void* buffer);

    MP_STORAGE_API int32_t mp_storage_write_atomic_utf8(
        const uint8_t* path_utf8,
        uint64_t path_length,
        const uint8_t* data,
        uint64_t data_size,
        MpStorageResult* out_result);

#ifdef __cplusplus
}
#endif

#endif
