// Independent ABI description for shadPS4 v.0.21.0. Mouse.h has no C prototypes.
#include <stdint.h>

typedef struct OrbisMouseOpenParam {
    uint8_t flag;
    uint8_t reserved[7];
} OrbisMouseOpenParam;

typedef struct OrbisMouseData {
    uint64_t timestamp;
    uint8_t connected;
    uint32_t buttons;
    int32_t x_axis, y_axis, wheel, tilt;
    uint8_t reserved[8];
} OrbisMouseData;

int32_t sceMouseInit(void);
int32_t sceMouseOpen(int32_t userId, int32_t type, int32_t index, OrbisMouseOpenParam *param);
int32_t sceMouseRead(int32_t handle, OrbisMouseData *data, int32_t count);
int32_t sceMouseClose(int32_t handle);
