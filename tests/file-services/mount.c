// Public OpenOrbis ABI and the checked shadPS4 mount result layout. The
// unmount signature is identical in the SDK and the emulator.
#include <orbis/libkernel.h>
#include <orbis/UserService.h>
#include "../../eng/bindings/shadps4/SaveData.h"
#include <fcntl.h>
#include <stdio.h>

extern int32_t sceSaveDataUmount(OrbisSaveDataMountPoint *point);

#define CHECK(expr) do { if (!(expr)) { printf("QUOTA C failed at %d: %s\n", __LINE__, #expr); return 1; } } while (0)

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    int user = -1;
    CHECK(!sceUserServiceInitialize(NULL));
    CHECK(!sceUserServiceGetInitialUser(&user));
    CHECK(!sceSaveDataInitialize3(NULL));
    OrbisSaveDataDirName name = {"quota"};
    OrbisSaveDataMount2 request = {
        .userId = user, .dirName = &name, .blocks = ORBIS_SAVE_DATA_BLOCKS_MIN2,
        .mountMode = ORBIS_SAVE_DATA_MOUNT_MODE_RDWR | ORBIS_SAVE_DATA_MOUNT_MODE_CREATE
    };
    OrbisSaveDataMountResult mounted = {0};
    CHECK(!sceSaveDataMount2(&request, &mounted));
    OrbisSaveDataMountPoint *point = &mounted.mountPoint;
    OrbisSaveDataMountInfo before = {0}, after = {0};
    CHECK(!sceSaveDataGetMountInfo(point, &before));
    CHECK(before.blocks == request.blocks && before.freeBlocks <= before.blocks);
    OrbisKernelStat st;
    CHECK(!sceKernelStat(point->data, &st));
    char path[64];
    snprintf(path, sizeof(path), "%s/bytes.bin", point->data);
    int fd = sceKernelOpen(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    CHECK(fd > 2);
    static const char block[ORBIS_SAVE_DATA_BLOCK_SIZE] = {0x2a};
    CHECK(sceKernelWrite(fd, block, sizeof(block)) == sizeof(block));
    CHECK(!sceKernelFsync(fd) && !sceKernelClose(fd));
    CHECK(!sceSaveDataGetMountInfo(point, &after));
    CHECK(after.blocks == before.blocks && after.freeBlocks + 1 == before.freeBlocks);
    printf("QUOTA C %s blockSize=%d blocks=%llu freeBefore=%llu freeAfter=%llu\n",
           point->data, ORBIS_SAVE_DATA_BLOCK_SIZE, (unsigned long long)before.blocks,
           (unsigned long long)before.freeBlocks, (unsigned long long)after.freeBlocks);
    CHECK(!sceSaveDataUmount(point));
    CHECK(sceSaveDataGetMountInfo(point, &after) < 0);
    CHECK((unsigned)sceKernelStat(point->data, &st) == ORBIS_KERNEL_ERROR_ENOENT);
    CHECK(!sceSaveDataTerminate());
    CHECK(!sceUserServiceTerminate());
    puts("QUOTA C PASS exit=0");
    return 0;
}
