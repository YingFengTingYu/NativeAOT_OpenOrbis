// Independent ABI description for shadPS4 v.0.21.0. Reuse matching OpenOrbis
// input and mount-point layouts. Never pass the 60 byte packed result type.
#define OrbisSaveDataMountResult OrbisLegacySaveDataMountResult
#include <orbis/_types/save_data.h>
#undef OrbisSaveDataMountResult

typedef struct OrbisSaveDataMountResult {
    OrbisSaveDataMountPoint mountPoint;
    uint64_t requiredBlocks;
    uint32_t unused;
    uint32_t mountStatus;
    uint8_t reserved[28];
} OrbisSaveDataMountResult;

_Static_assert(sizeof(OrbisLegacySaveDataMountResult) == 60, "check upstream layout");
_Static_assert(sizeof(OrbisSaveDataMountResult) == 64, "mount result");
_Static_assert(sizeof(OrbisSaveDataMount2) == 64, "mount request");
int32_t sceSaveDataInitialize3(void *param);
int32_t sceSaveDataMount2(const OrbisSaveDataMount2 *mount, OrbisSaveDataMountResult *result);
int32_t sceSaveDataGetMountInfo(const OrbisSaveDataMountPoint *point, OrbisSaveDataMountInfo *info);
int32_t sceSaveDataUmountWithBackup(const OrbisSaveDataMountPoint *point);
int32_t sceSaveDataTerminate(void);
