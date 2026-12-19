// Isolated shadPS4 control. The companion managed application links no C helpers.
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "Audio3d.h"
#include "CommonDialog.h"
#include "ErrorDialog.h"
#include "GnmDriver.h"
#include "Http.h"
// OpenOrbis pulls in a different RTC typedef through the IME/net dependencies.
#define OrbisRtcTick OrbisLegacyRtcTick
#include "ImeDialog.h"
#include "MsgDialog.h"
#include "Net.h"
#undef OrbisRtcTick
#include "Rtc.h"
#include "SaveDataDialog.h"
#include "SystemService.h"

#define REQUIRE(test) do { if (!(test)) { \
    printf("SERVICES C FAIL line=%d %s\n", __LINE__, #test); return 1; } } while (0)

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    OrbisRtcDateTime date = {2024, 2, 29, 23, 59, 59, 789123}, result = {0};
    OrbisRtcTick start = {0}, end = {0};
    REQUIRE(sceRtcCheckValid(&date) == 0);
    REQUIRE(sceRtcIsLeapYear(2024) == 1 && sceRtcIsLeapYear(2100) == 0);
    REQUIRE(sceRtcGetDaysInMonth(2024, 2) == 29);
    REQUIRE(sceRtcGetTickResolution() == 1000000);
    REQUIRE(sceRtcGetTick(&date, &start) == 0);
    REQUIRE(sceRtcTickAddSeconds(&end, &start, 1) == 0 && end.tick - start.tick == 1000000);
    // v.0.21.0 returns 1 for <= and 0 for >.
    REQUIRE(sceRtcCompareTick(&end, &start) == 0 && sceRtcCompareTick(&start, &end) == 1);
    REQUIRE(sceRtcSetTick(&result, &end) == 0);
    REQUIRE(result.year == 2024 && result.month == 3 && result.day == 1 && result.hour == 0 &&
            result.minute == 0 && result.second == 0 && result.microsecond == 789123);
    puts("SERVICE rtc leap=2024 march=1 micros=789123");

    // No sockets, DNS, requests or external traffic.
    REQUIRE(sceNetInit() == 0);
    uint32_t ipv4 = 0;
    char text[32] = {0};
    REQUIRE(sceNetInetPtonEx(2, "127.0.0.1", &ipv4, 0) == 1);
    REQUIRE(sceNetInetNtop(2, &ipv4, text, sizeof text) == text);
    REQUIRE(memcmp(text, "127.0.0.1", sizeof "127.0.0.1") == 0);
    OrbisNetEtherAddr address = {0};
    REQUIRE(sceNetEtherStrton("00:01:02:03:04:05", &address) == 0);
    REQUIRE(sceNetEtherNtostr(&address, text, sizeof text) == 0);
    REQUIRE(memcmp(text, "00:01:02:03:04:05", sizeof "00:01:02:03:04:05") == 0);
    REQUIRE(sceNetEpollCreate(NULL, 1) < 0);
    int32_t *error = sceNetErrnoLoc();
    REQUIRE(error && *error != 0);
    int epoll = sceNetEpollCreate("bindings", 0);
    REQUIRE(epoll >= 0);
    OrbisNetEpollEvent event = {0};
    REQUIRE(sceNetEpollWait(epoll, &event, 1, 1000) == 0);
    REQUIRE(sceNetEpollDestroy(epoll) == 0);
    puts("SERVICE net ipv4=loopback ethernet=roundtrip epoll=timeout");

    char escaped[16] = {0}, decoded[16] = {0};
    uint64_t needed = 0;
    REQUIRE(sceHttpUriEscape(escaped, &needed, sizeof escaped, "A B") == 0);
    REQUIRE(needed == 6 && memcmp(escaped, "A%20B", 6) == 0);
    REQUIRE(sceHttpUriUnescape(decoded, &needed, sizeof decoded, escaped) == 0);
    REQUIRE(needed == 4 && memcmp(decoded, "A B", 4) == 0);
    const char line[] = "HTTP/1.1 204 No Content\r\n";
    int32_t major, minor, code;
    const char *phrase = NULL;
    uint64_t length = 0;
    REQUIRE(sceHttpParseStatusLine(line, sizeof line - 1, &major, &minor, &code, &phrase, &length) > 0);
    REQUIRE(major == 1 && minor == 1 && code == 204 && phrase == line + 12 &&
            length == 11 && memcmp(phrase, " No Content", 11) == 0);
    puts("SERVICE http escape=roundtrip code=204 reason=verified");

    // Command words stay in guest memory. Nothing is submitted to the GPU.
    uint32_t words[256] = {0}, indices[3] = {0, 1, 2};
    REQUIRE(sceGnmDispatchInitDefaultHardwareState(words, 256) == 256 && words[0] != 0);
    REQUIRE(sceGnmDispatchDirect(words, 8, 3, 5, 7, 0) < 0);
    REQUIRE(sceGnmDispatchDirect(words, 9, 3, 5, 7, 0) == 0);
    REQUIRE(words[1] == 3 && words[2] == 5 && words[3] == 7);
    REQUIRE(sceGnmDrawIndex(words, 10, 3, (uintptr_t)indices, 0, 0) == 0);
    REQUIRE(words[1] == 3 && words[4] == 3 && words[2] == (uint32_t)(uintptr_t)indices &&
            words[3] == (uintptr_t)indices >> 32);
    REQUIRE(sceGnmInsertPopMarker(words, 6) == 0);
    puts("SERVICE gnm dispatch=3x5x7 indices=3 short-buffer=rejected");

    OrbisAudio3dOpenParameters parameters = {.num_beds = 99};
    REQUIRE(sceAudio3dGetDefaultOpenParameters(&parameters) == 0);
    REQUIRE(parameters.size_this == 32 && parameters.granularity == 256 && parameters.max_objects == 512 &&
            parameters.queue_depth == 2 && parameters.buffer_mode == 2 && parameters.num_beds == 99);
    puts("SERVICE audio3d granularity=256 max-objects=512 bounded-write=32");

    REQUIRE(sceCommonDialogInitialize() == 0 && !sceCommonDialogIsUsed());
    REQUIRE(sceErrorDialogInitialize() == 0);
    REQUIRE(sceErrorDialogGetStatus() == 1 && sceErrorDialogUpdateStatus() == 1);
    REQUIRE(sceErrorDialogTerminate() == 0 && sceErrorDialogGetStatus() == 0);
    REQUIRE(sceSaveDataDialogInitialize() == 0 && sceCommonDialogIsUsed());
    REQUIRE(sceSaveDataDialogGetStatus() == 1 && sceSaveDataDialogUpdateStatus() == 1);
    REQUIRE(sceSaveDataDialogTerminate() == 0 && !sceCommonDialogIsUsed());
    REQUIRE(sceMsgDialogGetStatus() == 0 && sceImeDialogGetStatus() == 0);
    puts("SERVICE dialogs error=cycle save=cycle msg=idle ime=idle");

    OrbisSystemServiceDisplaySafeAreaInfo info = {0};
    OrbisSystemServiceEvent message = {0};
    REQUIRE(sceSystemServiceGetDisplaySafeAreaInfo(&info) == 0 && info.ratio == 1.0f);
    REQUIRE((uint32_t)sceSystemServiceReceiveEvent(&message) == 0x80a10004u);
    puts("SERVICE system safe-area=1 events=empty");
    puts("SERVICES C PASS exit=0");
    return 0;
}
