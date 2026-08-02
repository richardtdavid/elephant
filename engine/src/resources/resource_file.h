#pragma once

#include "defines.h"

typedef struct resource_file {
    u8* data;
    u64 size;
} resource_file;

// out_file must not own data. Failed reads leave it unchanged.
b8 resource_file_measure(const char* path, u64 maximum_size, u64* out_size);
b8 resource_file_read_into(const char* path, u8* data, u64 size);
b8 resource_file_read(const char* path, u64 maximum_size, resource_file* out_file);
void resource_file_destroy(resource_file* file);
