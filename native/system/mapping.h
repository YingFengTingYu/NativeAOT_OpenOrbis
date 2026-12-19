#pragma once
#include "pal_io.h"

// Keep memory object handles disjoint from libkernel fds and socket_io.h.
enum { OrbisMemoryTag = 0x20000000 };
static inline bool orbis_memory_id(intptr_t fd)
{
    return fd >= OrbisMemoryTag && fd < 2 * OrbisMemoryTag;
}

int orbis_track_open(int fd, int access);
int orbis_close_file(intptr_t fd);
int orbis_memory_stat(int fd, FileStatus *out);
int orbis_memory_resize(int fd, int64_t capacity);
