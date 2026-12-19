#include <stdint.h>
#include <stdio.h>
#include <unicode/utypes.h>
#include "pal_icushim.h"
#include "pal_casing.h"
#include "pal_normalization.h"

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    puts("ICU C entered");
    if (!GlobalizationNative_LoadICU()) return 11;
    unsigned version = GlobalizationNative_GetICUVersion();
    printf("ICU C version=%u.%u\n", version >> 24, (version >> 16) & 255);
    if (version >> 16 != 0x4e01) return 12;
    UChar tr[] = {'i'}, buffer[128];
    GlobalizationNative_ChangeCaseTurkish(tr, 1, buffer, 1, 1);
    if (buffer[0] != 0x130) return 13;
    UChar source[] = {'e',0x301};
    if (GlobalizationNative_NormalizeString(FormC, source, 2, buffer, 128) != 1 ||
        buffer[0] != 0xe9) return 14;
    UChar zh[] = {'z','h','-','C','N',0};
    if (!GlobalizationNative_GetLocaleName(zh, buffer, 128) || buffer[0] != 'z' || buffer[1] != 'h') return 15;
    int count = GlobalizationNative_GetLocales(NULL, 0);
    printf("ICU C locale buffer length=%d\n", count);
    if (count < 1000) return 16;
    puts("ICU C PASS exit=0");
    return 0;
}
