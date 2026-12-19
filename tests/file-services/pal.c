// Test the exact .NET PAL entry points in a small guest with no managed code.
#include "pal_io.h"
#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { printf("LOCK PAL failed at %d, errno=%d: %s\n", __LINE__, errno, #expr); return 1; } } while (0)

enum { Shared = 0, Exclusive = 1, Release = 2 };
static uint32_t state = 0x91c23a51;

static unsigned sample(unsigned limit)
{
    state = state * 1664525u + 1013904223u;
    return (state >> 8) % limit;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *path = "/temp/advisory.bin";
    intptr_t a = SystemNative_Open(path, PAL_O_RDWR | PAL_O_CREAT | PAL_O_EXCL, 0600);
    intptr_t b = SystemNative_Open(path, PAL_O_RDWR, 0);
    intptr_t c = SystemNative_Open(path, PAL_O_RDWR, 0);
    CHECK(a > 2 && b > 2 && c > 2);
    CHECK(SystemNative_LockFileRegion(-1, 0, 1, Shared) == -1 && errno == EBADF);
    CHECK(SystemNative_LockFileRegion(a, -1, 1, Shared) == -1 && errno == EINVAL);
    CHECK(SystemNative_LockFileRegion(a, 0, -1, Release) == -1 && errno == EINVAL);
    CHECK(SystemNative_LockFileRegion(a, 0, 1, 3) == -1 && errno == EINVAL);
    CHECK(SystemNative_LockFileRegion(a, INT64_MAX, 2, Exclusive) == -1 && errno == EOVERFLOW);
    CHECK(!SystemNative_LockFileRegion(a, INT64_MAX, 1, Exclusive));
    CHECK(SystemNative_LockFileRegion(b, 0, 0, Shared) == -1 && errno == EAGAIN);
    CHECK(!SystemNative_LockFileRegion(a, 0, 0, Release));
    intptr_t reader = SystemNative_Open(path, PAL_O_RDONLY, 0);
    intptr_t writer = SystemNative_Open(path, PAL_O_WRONLY, 0);
    CHECK(reader > 2 && writer > 2);
    CHECK(SystemNative_LockFileRegion(reader, 0, 1, Exclusive) == -1 && errno == EBADF);
    CHECK(SystemNative_LockFileRegion(writer, 0, 1, Shared) == -1 && errno == EBADF);
    CHECK(!SystemNative_Close(reader) && !SystemNative_Close(writer));
    CHECK(SystemNative_LockFileRegion(reader, 0, 1, Shared) == -1 && errno == EBADF);
    puts("LOCK PAL invalid arguments, access modes, overflow and closed handles PASS");

    // A byte-wise oracle independent of the PAL interval algorithm. Include
    // repeated locks, shared/exclusive transitions, splits, merges and holes.
    enum { Owners = 3, Bytes = 64, Steps = 1024 };
    intptr_t files[Owners] = {a, b, c};
    // The extra byte represents the still-open interval beyond all finite
    // operations. In particular, unlocking [0,64) after [0,infinity) leaves it.
    uint8_t held[Owners][Bytes + 1];
    memset(held, Release, sizeof(held));
    int conflicts = 0;
    for (int step = 0; step < Steps; ++step) {
        int owner = sample(Owners), start = sample(Bytes);
        int length = sample(Bytes - start + 1), type = sample(3);
        int end = length ? start + length : Bytes + 1;
        bool conflict = false;
        for (int who = 0; who < Owners; ++who) {
            if (who == owner || type == Release) continue;
            for (int i = start; i < end; ++i)
                if (held[who][i] != Release && (type == Exclusive || held[who][i] == Exclusive))
                    conflict = true;
        }
        int rc = SystemNative_LockFileRegion(files[owner], start, length, (int16_t)type);
        if ((rc != 0) != conflict)
            printf("LOCK mismatch step=%d owner=%d start=%d length=%d type=%d expectedConflict=%d\n",
                   step, owner, start, length, type, conflict);
        if (conflict) {
            CHECK(rc == -1 && errno == EAGAIN);
            ++conflicts;
        } else {
            CHECK(!rc);
            memset(&held[owner][start], type, (size_t)(end - start));
        }
    }
    CHECK(conflicts > 0);
    printf("LOCK PAL three handles, %d reference comparisons, %d conflicts PASS\n", Steps, conflicts);
    CHECK(!SystemNative_Close(a) && !SystemNative_Close(b));
    CHECK(!SystemNative_LockFileRegion(c, 0, 0, Exclusive) && !SystemNative_Close(c));
    puts("LOCK PAL PASS exit=0");
    return 0;
}
