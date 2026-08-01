#include "platform/platform.h"

#include <stdlib.h>
#include <string.h>

char* platform_path_join(const char* directory, const char* relative_path) {
    if (!directory || !relative_path) {
        return 0;
    }

    size_t directory_length = strlen(directory);
    size_t relative_start = 0;
    while (relative_path[relative_start] == '/' || relative_path[relative_start] == '\\') {
        ++relative_start;
    }
    size_t relative_length = strlen(relative_path + relative_start);
    b8 needs_separator = directory_length > 0 && directory[directory_length - 1U] != '/' &&
                         directory[directory_length - 1U] != '\\';
    size_t extra_size = needs_separator ? 2U : 1U;
    if (relative_length > SIZE_MAX - extra_size ||
        directory_length > SIZE_MAX - relative_length - extra_size) {
        return 0;
    }

    size_t path_size = directory_length + relative_length + extra_size;
    char* path = platform_allocate((u64)path_size, FALSE);
    if (!path) {
        return 0;
    }
    memcpy(path, directory, directory_length);
    size_t output_index = directory_length;
#if EPHPLATFORM_WINDOWS
    const char separator = '\\';
#else
    const char separator = '/';
#endif
    if (needs_separator) {
        path[output_index++] = separator;
    }
    for (size_t index = 0; index < relative_length; ++index) {
        char character = relative_path[relative_start + index];
        path[output_index++] = character == '/' || character == '\\' ? separator : character;
    }
    path[output_index] = '\0';
    return path;
}

#if EPHPLATFORM_WINDOWS

#include <Windows.h>

char* platform_get_executable_directory(void) {
    DWORD capacity = 256U;
    wchar_t* wide_path = 0;
    DWORD length = 0;

    while (capacity <= 32768U) {
        wide_path = malloc((size_t)capacity * sizeof(*wide_path));
        if (!wide_path) {
            return 0;
        }
        SetLastError(ERROR_SUCCESS);
        length = GetModuleFileNameW(0, wide_path, capacity);
        if (length > 0 && length < capacity) {
            break;
        }
        free(wide_path);
        wide_path = 0;
        if (length == 0 || capacity == 32768U) {
            return 0;
        }
        capacity *= 2U;
        if (capacity > 32768U) {
            capacity = 32768U;
        }
    }

    DWORD separator = length;
    while (separator > 0 && wide_path[separator - 1U] != L'\\' &&
           wide_path[separator - 1U] != L'/') {
        --separator;
    }
    if (separator == 0) {
        free(wide_path);
        return 0;
    }
    --separator;
    if (separator == 2U && wide_path[1] == L':') {
        wide_path[3] = L'\0';
    } else {
        wide_path[separator] = L'\0';
    }

    int utf8_size = WideCharToMultiByte(
        CP_UTF8,
        WC_ERR_INVALID_CHARS,
        wide_path,
        -1,
        0,
        0,
        0,
        0
    );
    if (utf8_size <= 0) {
        free(wide_path);
        return 0;
    }
    char* path = platform_allocate((u64)utf8_size, FALSE);
    if (!path || WideCharToMultiByte(
            CP_UTF8,
            WC_ERR_INVALID_CHARS,
            wide_path,
            -1,
            path,
            utf8_size,
            0,
            0
        ) != utf8_size) {
        platform_free(path, FALSE);
        free(wide_path);
        return 0;
    }

    free(wide_path);
    return path;
}

#elif EPHPLATFORM_LINUX

#include <unistd.h>

char* platform_get_executable_directory(void) {
    u64 capacity = 256U;

    while (capacity <= 1024U * 1024U) {
        char* path = platform_allocate(capacity, FALSE);
        if (!path) {
            return 0;
        }
        ssize_t length = readlink("/proc/self/exe", path, (size_t)capacity - 1U);
        if (length >= 0 && (u64)length < capacity - 1U) {
            path[length] = '\0';
            size_t separator = (size_t)length;
            while (separator > 0 && path[separator - 1U] != '/') {
                --separator;
            }
            if (separator == 0) {
                platform_free(path, FALSE);
                return 0;
            }
            --separator;
            path[separator == 0 ? 1U : separator] = '\0';
            return path;
        }
        platform_free(path, FALSE);
        if (length < 0) {
            return 0;
        }
        capacity *= 2U;
    }
    return 0;
}

#endif
