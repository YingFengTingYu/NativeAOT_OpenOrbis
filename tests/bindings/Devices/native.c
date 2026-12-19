// Control for shadPS4 v.0.21.0. No native code is linked into the C# sample.
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <orbis/UserService.h>
#define OrbisKeyboardData OrbisLegacyKeyboardData
#define sceKeyboardReadState legacyKeyboardReadState
#include <orbis/Keyboard.h>
#undef sceKeyboardReadState
#undef OrbisKeyboardData
#include "Keyboard.h"
#include "Mouse.h"
#include "SaveData.h"
// Include the regular unmount declaration without importing conflicting prototypes.
#define sceSaveDataInitialize3 legacySaveDataInitialize3
#define sceSaveDataMount2 legacySaveDataMount2
#define sceSaveDataGetMountInfo legacySaveDataGetMountInfo
#define sceSaveDataUmountWithBackup legacySaveDataUmountWithBackup
#define sceSaveDataTerminate legacySaveDataTerminate
#include <orbis/SaveData.h>
#undef sceSaveDataInitialize3
#undef sceSaveDataMount2
#undef sceSaveDataGetMountInfo
#undef sceSaveDataUmountWithBackup
#undef sceSaveDataTerminate

#define CHECK(call) do { int rc = (call); if (rc < 0) { \
    printf("FAILED %s = 0x%08x\n", #call, (unsigned int)rc); return __LINE__; } } while (0)

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    CHECK(sceUserServiceInitialize(NULL));
    int user = -1;
    CHECK(sceUserServiceGetInitialUser(&user));
    CHECK(sceKeyboardInit());
    int keyboard = sceKeyboardOpen(user, 0, 0, NULL);
    CHECK(keyboard);
    OrbisKeyboardReadBuffer keys = {0};
    if (sceKeyboardReadState(-1, &keys) >= 0) return 11;
    CHECK(sceKeyboardReadState(keyboard, &keys));
    if (keys.state.nkeys != 0) return 12;
    CHECK(sceKeyboardClose(keyboard));
    puts("DEVICE keyboard disabled=1 invalid-handle=rejected");

    CHECK(sceMouseInit());
    int mouse = sceMouseOpen(user, 0, 0, NULL);
    CHECK(mouse);
    OrbisMouseData data = {.connected = 1};
    if (sceMouseRead(mouse, &data, 0) >= 0) return 13;
    if (sceMouseRead(mouse, &data, 1) != 1 || data.connected != 0) return 14;
    CHECK(sceMouseClose(mouse));
    puts("DEVICE mouse disconnected=1 invalid-count=rejected");

    CHECK(sceSaveDataInitialize3(NULL));
    OrbisSaveDataDirName name = {"bindings"};
    OrbisSaveDataMount2 request = {.userId = user, .dirName = &name,
        .blocks = ORBIS_SAVE_DATA_BLOCKS_MIN2, .mountMode = ORBIS_SAVE_DATA_MOUNT_MODE_RDWR |
                                                          ORBIS_SAVE_DATA_MOUNT_MODE_CREATE};
    OrbisSaveDataMountResult mounted = {0};
    if (sceSaveDataMount2(NULL, &mounted) >= 0) return 15;
    CHECK(sceSaveDataMount2(&request, &mounted));
    OrbisSaveDataMountInfo info = {0};
    CHECK(sceSaveDataGetMountInfo(&mounted.mountPoint, &info));
    if (info.blocks != request.blocks || info.freeBlocks > info.blocks) return 16;
    CHECK(sceSaveDataUmount(&mounted.mountPoint));
    if (sceSaveDataUmountWithBackup(&mounted.mountPoint) >= 0) return 17;
    CHECK(sceSaveDataTerminate());
    printf("DEVICE save blocks=%llu invalid-request=rejected unmounted=rejected\n", (unsigned long long)info.blocks);
    CHECK(sceUserServiceTerminate());
    puts("DEVICES C PASS exit=0");
    return 0;
}
