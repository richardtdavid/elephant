#include "resources/resource_file.h"

#include "platform/platform.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#if defined(EPHPLATFORM_WINDOWS)
#include <Windows.h>
#include <wchar.h>
#endif

static FILE* resource_file_open(const char* path) {
#if defined(EPHPLATFORM_WINDOWS)
    int wide_length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, 0, 0);
    wchar_t* wide_path;
    FILE* file = 0;
    errno_t open_result;

    if (wide_length <= 0 || (u64)wide_length > UINT64_MAX / (u64)sizeof(*wide_path)) {
        return 0;
    }
    wide_path = malloc((size_t)wide_length * sizeof(*wide_path));
    if (!wide_path) {
        return 0;
    }
    if (MultiByteToWideChar(
            CP_UTF8,
            MB_ERR_INVALID_CHARS,
            path,
            -1,
            wide_path,
            wide_length
        ) != wide_length) {
        free(wide_path);
        return 0;
    }

    open_result = _wfopen_s(&file, wide_path, L"rb");
    free(wide_path);
    if (open_result != 0) {
        return 0;
    }
    return file;
#else
    return fopen(path, "rb");
#endif
}

static b8 resource_file_size(FILE* file, u64* out_size) {
#if defined(EPHPLATFORM_WINDOWS)
    __int64 file_size;

    if (_fseeki64(file, 0, SEEK_END) != 0) {
        return FALSE;
    }
    file_size = _ftelli64(file);
    if (file_size < 0 || _fseeki64(file, 0, SEEK_SET) != 0) {
        return FALSE;
    }
#else
    long file_size;

    if (fseek(file, 0, SEEK_END) != 0) {
        return FALSE;
    }
    file_size = ftell(file);
    if (file_size < 0 || fseek(file, 0, SEEK_SET) != 0) {
        return FALSE;
    }
#endif

    *out_size = (u64)file_size;
    return TRUE;
}

b8 resource_file_read(const char* path, u64 maximum_size, resource_file* out_file) {
    resource_file loaded_file = {0};

    if (!path || !out_file || out_file->data) {
        return FALSE;
    }
    if (!resource_file_measure(path, maximum_size, &loaded_file.size)) {
        return FALSE;
    }

    loaded_file.data = platform_allocate(loaded_file.size, FALSE);
    if (!loaded_file.data) {
        return FALSE;
    }
    if (!resource_file_read_into(path, loaded_file.data, loaded_file.size)) {
        platform_free(loaded_file.data, FALSE);
        return FALSE;
    }

    *out_file = loaded_file;
    return TRUE;
}

b8 resource_file_measure(const char* path, u64 maximum_size, u64* out_size) {
    FILE* file;
    u64 size;

    if (!path || maximum_size == 0 || !out_size) {
        return FALSE;
    }
    file = resource_file_open(path);
    if (!file) {
        return FALSE;
    }
    b8 valid = resource_file_size(file, &size) && size > 0 && size <= maximum_size &&
               size <= (u64)SIZE_MAX;
    if (fclose(file) != 0) {
        valid = FALSE;
    }
    if (!valid) {
        return FALSE;
    }
    *out_size = size;
    return TRUE;
}

b8 resource_file_read_into(const char* path, u8* data, u64 size) {
    if (!path || !data || size == 0 || size > (u64)SIZE_MAX) {
        return FALSE;
    }
    FILE* file = resource_file_open(path);
    if (!file) {
        return FALSE;
    }

    size_t requested_size = (size_t)size;
    size_t bytes_read = fread(data, 1U, requested_size, file);
    b8 valid = bytes_read == requested_size && ferror(file) == 0;
    if (fclose(file) != 0) {
        valid = FALSE;
    }
    return valid;
}

void resource_file_destroy(resource_file* file) {
    if (!file) {
        return;
    }
    if (file->data) {
        platform_free(file->data, FALSE);
    }
    file->data = 0;
    file->size = 0;
}
