#include <orbis/GnmDriver.h>
#include <orbis/libkernel.h>
#include <stdint.h>
#include <stdio.h>

int main(void) {
    const uint64_t start = sceKernelGetProcessTime();
    if (sceKernelUsleep(2000) || sceKernelGetProcessTime() <= start) return 31;
    puts("GENERATED kernel clock advanced");

    uint32_t state[256] = {0};
    const int words = sceGnmDrawInitDefaultHardwareState350(state, 256);
    if (words <= 0 || words > 256 || !state[0]) return 32;
    printf("GENERATED gnm words=%d first=%08x\n", words, state[0]);
    puts("GENERATED C PASS exit=0");
    return 0;
}
