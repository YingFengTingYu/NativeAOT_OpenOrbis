// Time conversion and calendar arithmetic on the pinned shadPS4 ABI.
// Do not import the 14-byte OpenOrbis TimeTable into this profile.
#include <stdint.h>
#include <time.h>

typedef struct OrbisRtcTick {
    uint64_t tick;
} OrbisRtcTick;

typedef struct OrbisRtcDateTime {
    uint16_t year, month, day, hour, minute, second;
    uint32_t microsecond;
} OrbisRtcDateTime;

_Static_assert(sizeof(time_t) == 8, "64-bit Unix time");
_Static_assert(sizeof(OrbisRtcDateTime) == 16, "calendar");

int32_t sceRtcCheckValid(OrbisRtcDateTime *time);
int32_t sceRtcCompareTick(OrbisRtcTick *first, OrbisRtcTick *second);
int32_t sceRtcConvertLocalTimeToUtc(OrbisRtcTick *local, OrbisRtcTick *utc);
int32_t sceRtcConvertUtcToLocalTime(OrbisRtcTick *utc, OrbisRtcTick *local);
int32_t sceRtcFormatRFC2822(char *text, const OrbisRtcTick *utc, int32_t minutes);
int32_t sceRtcFormatRFC2822LocalTime(char *text, const OrbisRtcTick *utc);
int32_t sceRtcFormatRFC3339(char *text, const OrbisRtcTick *utc, int32_t minutes);
int32_t sceRtcFormatRFC3339LocalTime(char *text, const OrbisRtcTick *utc);
int32_t sceRtcGetCurrentClock(OrbisRtcDateTime *time, int32_t zone);
int32_t sceRtcGetCurrentClockLocalTime(OrbisRtcDateTime *time);
int32_t sceRtcGetCurrentTick(OrbisRtcTick *tick);
int32_t sceRtcGetDayOfWeek(int32_t year, int32_t month, int32_t day);
int32_t sceRtcGetDaysInMonth(int32_t year, int32_t month);
int32_t sceRtcGetDosTime(OrbisRtcDateTime *time, uint32_t *packed);
int32_t sceRtcGetTick(OrbisRtcDateTime *time, OrbisRtcTick *tick);
uint32_t sceRtcGetTickResolution(void);
int32_t sceRtcGetTime_t(OrbisRtcDateTime *time, time_t *seconds);
int32_t sceRtcGetWin32FileTime(OrbisRtcDateTime *time, uint64_t *fileTime);
int32_t sceRtcIsLeapYear(int32_t year);
int32_t sceRtcParseDateTime(OrbisRtcTick *utc, const char *text);
int32_t sceRtcParseRFC3339(OrbisRtcTick *utc, const char *text);
int32_t sceRtcSetDosTime(OrbisRtcDateTime *time, uint32_t packed);
int32_t sceRtcSetTick(OrbisRtcDateTime *time, OrbisRtcTick *tick);
int32_t sceRtcSetTime_t(OrbisRtcDateTime *time, time_t seconds);
int32_t sceRtcSetWin32FileTime(OrbisRtcDateTime *time, int64_t fileTime);
int32_t sceRtcTickAddDays(OrbisRtcTick *result, OrbisRtcTick *start, int32_t days);
int32_t sceRtcTickAddHours(OrbisRtcTick *result, OrbisRtcTick *start, int32_t hours);
int32_t sceRtcTickAddMicroseconds(OrbisRtcTick *result, OrbisRtcTick *start, int64_t micros);
int32_t sceRtcTickAddMinutes(OrbisRtcTick *result, OrbisRtcTick *start, int64_t minutes);
int32_t sceRtcTickAddMonths(OrbisRtcTick *result, OrbisRtcTick *start, int32_t months);
int32_t sceRtcTickAddSeconds(OrbisRtcTick *result, OrbisRtcTick *start, int64_t seconds);
int32_t sceRtcTickAddTicks(OrbisRtcTick *result, OrbisRtcTick *start, int64_t ticks);
int32_t sceRtcTickAddWeeks(OrbisRtcTick *result, OrbisRtcTick *start, int32_t weeks);
int32_t sceRtcTickAddYears(OrbisRtcTick *result, OrbisRtcTick *start, int32_t years);
