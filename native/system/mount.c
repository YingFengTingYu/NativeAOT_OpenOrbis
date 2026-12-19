// DriveInfo on the public shadPS4 target. The SDK's statvfs route currently
// returns an empty result. Only mounted SaveData volumes have a queryable quota.
#include <stdio.h>
#include "pal_io.h"
#include "pal_mount.h"
#include "../../eng/bindings/shadps4/SaveData.h"

_Static_assert(sizeof(OrbisSaveDataMountPoint) == 16 &&
               sizeof(OrbisSaveDataMountInfo) == 48 &&
               offsetof(OrbisSaveDataMountInfo, freeBlocks) == 8, "SaveData mount ABI");

static int mount_error(int code)
{
    errno = code;
    return -1;
}

static int directory(const char *name)
{
    FileStatus status;
    if (SystemNative_Stat(name, &status)) return -1;
    return (status.Mode & PAL_S_IFMT) == PAL_S_IFDIR ? 0 : mount_error(ENOTDIR);
}

static OrbisSaveDataMountPoint save_point(int index)
{
    OrbisSaveDataMountPoint point = {0};
    snprintf(point.data, sizeof(point.data), "/savedata%d", index);
    return point;
}

int32_t SystemNative_GetAllMountPoints(MountPointFound found, void *context)
{
    if (!found) return mount_error(EFAULT);
    // Enumerate the application's known roots only when visible. Do not
    // initialize services, mount any saves or expose host-side volumes.
    static const char *const roots[] = { "/app0", "/data", "/temp", "/download0" };
    for (size_t i = 0; i < sizeof(roots) / sizeof(roots[0]); ++i)
        if (!directory(roots[i])) found(context, roots[i]);
    for (int i = 0; i < ORBIS_SAVE_DATA_MOUNT_MAX_COUNT; ++i) {
        OrbisSaveDataMountPoint point = save_point(i);
        if (!directory(point.data)) found(context, point.data);
    }
    return 0;
}

int32_t SystemNative_GetFileSystemTypeNameForMountPoint(
    const char *name, char *buffer, int32_t length, int64_t *format)
{
    if (!name || !buffer || !format) return mount_error(EFAULT);
    if (length <= 0) return mount_error(EINVAL);
    if (directory(name)) return -1;
    // A guest mount name does not identify its underlying filesystem.
    return mount_error(ENOTSUP);
}

int32_t SystemNative_GetSpaceInfoForMountPoint(const char *name, MountPointInformation *out)
{
    if (!name || !out) return mount_error(EFAULT);
    if (directory(name)) return -1;
    size_t length = strlen(name);
    while (length > 1 && name[length - 1] == '/') --length;
    for (int i = 0; i < ORBIS_SAVE_DATA_MOUNT_MAX_COUNT; ++i) {
        OrbisSaveDataMountPoint point = save_point(i);
        if (strlen(point.data) != length || memcmp(name, point.data, length)) continue;
        OrbisSaveDataMountInfo info = {0};
        // Use the checked emulator prototype. The stock 0.5.4 header lacks
        // the error return and its packed MountResult is not used here.
        int32_t rc = sceSaveDataGetMountInfo(&point, &info);
        if ((uint32_t)rc == 0x809f0004u) return mount_error(ENOENT); // unmounted during query
        if ((uint32_t)rc == 0x809f0001u) return mount_error(ENOTSUP); // service not initialized
        if (rc || !info.blocks) return mount_error(EIO);
        if (info.freeBlocks > info.blocks || info.blocks > INT64_MAX / ORBIS_SAVE_DATA_BLOCK_SIZE)
            return mount_error(EOVERFLOW);
        // SaveData reports one free-block counter for this application's
        // quota. There is no additional system-reserved portion in that value.
        *out = (MountPointInformation) {
            .TotalSize = info.blocks * ORBIS_SAVE_DATA_BLOCK_SIZE,
            .TotalFreeSpace = info.freeBlocks * ORBIS_SAVE_DATA_BLOCK_SIZE,
            .AvailableFreeSpace = info.freeBlocks * ORBIS_SAVE_DATA_BLOCK_SIZE
        };
        return 0;
    }
    return mount_error(ENOTSUP);
}
