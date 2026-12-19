// Read-only system event and safe-area queries on shadPS4.
#include <stdint.h>

typedef struct OrbisSystemServiceDisplaySafeAreaInfo {
    float ratio;
    uint8_t reserved[128];
} OrbisSystemServiceDisplaySafeAreaInfo;

typedef struct OrbisSystemServiceEvent {
    int32_t eventType;
    uint8_t param[8192];
} OrbisSystemServiceEvent;

int32_t sceSystemServiceGetDisplaySafeAreaInfo(OrbisSystemServiceDisplaySafeAreaInfo *info);
int32_t sceSystemServiceReceiveEvent(OrbisSystemServiceEvent *event);
