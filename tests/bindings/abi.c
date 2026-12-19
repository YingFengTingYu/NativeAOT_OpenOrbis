// Native reference compiled against the public OpenOrbis headers for x86_64-ps4-elf.
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <orbis/AudioOut.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>
#include <orbis/VideoOut.h>

// The OpenOrbis declaration here is a void() placeholder. Keep every other declaration.
#define sceSystemServiceGetStatus untyped_status_placeholder
#include <orbis/SystemService.h>
#undef sceSystemServiceGetStatus

// shadPS4 11557f2eb60b3b00712c8887c30852de7615d6df
// src/core/libraries/system/systemservice.h:86,488 and systemservice.cpp:1778.
// Only the prefix is specified. Never assign a fixed length to reserved[].
typedef struct {
    int32_t event_num;
    _Bool is_system_ui_overlaid, is_in_background_execution, is_cpu_mode7_cpu_normal;
    _Bool is_game_live_streaming_on_air, is_out_of_vr_play_area;
    uint8_t reserved[];
} OrbisSystemServiceStatus;

extern int32_t sceSystemServiceGetStatus(OrbisSystemServiceStatus *);
_Static_assert(offsetof(OrbisSystemServiceStatus, reserved) == 9, "status prefix");
_Static_assert(sizeof(OrbisUserServiceUserId) == 4, "user ID");
_Static_assert(sizeof(OrbisKernelEqueue) == 8, "event queue");

static int verify_status(void)
{
    _Alignas(8) uint8_t memory[256];
    memset(memory, 0xA5, sizeof memory);
    OrbisSystemServiceStatus *status = (OrbisSystemServiceStatus *)memory;
    int rc = sceSystemServiceGetStatus(status);
    if (rc || status->event_num < 0) return 1;
    // Pinned emulator reports five one-byte booleans, with only CPU mode set.
    const uint8_t expected[] = { 0, 0, 1, 0, 0 };
    if (memcmp(memory + 4, expected, sizeof expected)) return 2;
    for (size_t i = offsetof(OrbisSystemServiceStatus, reserved); i < sizeof memory; i++)
        if (memory[i] != 0xA5) return 3;
    puts("STATUS 9 bytes written, bytes 9..255 untouched");
    return 0;
}

// OpenOrbis declares both controller queries with OrbisPadInformation*.
// shadPS4 11557f2 pad.cpp:178 clears an extended object before writing the base.
// Always pass excess storage. Do not reproduce this call on an unpadded object.
static int verify_pad_extent(void)
{
    int init = sceUserServiceInitialize(NULL);
    if (init && (uint32_t)init != ORBIS_USER_SERVICE_ERROR_ALREADY_INITIALIZED) return 4;
    int user, handle = -1, rc = 5;
    if (sceUserServiceGetInitialUser(&user) || scePadInit()) goto done;
    handle = scePadOpen(user, ORBIS_PAD_PORT_TYPE_STANDARD, 0, NULL);
    if (handle < 0) goto done;
    _Alignas(8) uint8_t memory[256];
    memset(memory, 0xA5, sizeof memory);
    if (scePadGetControllerInformation(handle, (OrbisPadInformation *)memory)) goto done;
    for (size_t i = sizeof(OrbisPadInformation); i < sizeof memory; ++i)
        if (memory[i] != 0xA5) goto done;
    memset(memory, 0xA5, sizeof memory);
    if (scePadGetExtControllerInformation(handle, (OrbisPadInformation *)memory)) goto done;
    size_t extent = sizeof memory;
    while (extent && memory[extent - 1] == 0xA5) --extent;
    printf("PAD extent base=%zu extended=%zu capacity=%zu\n",
           sizeof(OrbisPadInformation), extent, sizeof memory);
    if (extent != 44 || sizeof(OrbisPadInformation) != 28) goto done;
    for (size_t i = sizeof(OrbisPadInformation); i < extent; ++i)
        if (memory[i] != 0) goto done;
    rc = 0;
done:
    if (handle >= 0 && scePadClose(handle)) rc = 6;
    if (!init && sceUserServiceTerminate()) rc = 7;
    return rc;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    int rc = verify_status();
    if (rc) return rc;
    rc = verify_pad_extent();
    if (rc) return rc;
#define ABI(key, value) printf("ABI %s %u\n", key, (uint32_t)(value))
#include "checks.inc"
    puts("BINDINGS ABI C PASS exit=0");
    return 0;
}
