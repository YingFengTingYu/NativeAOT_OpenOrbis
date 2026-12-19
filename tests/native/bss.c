#include <stdint.h>
#include <stdio.h>

// A section starting at a page boundary with a short final page. This
// reproduces the BSS hole formerly exposed by the delegate data table.
static volatile uint8_t table[2 * 16384 + 512] __attribute__((aligned(16384)));

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("BSS aligned=%u bytes=%zu\n", (unsigned)((uintptr_t)table % 16384 == 0), sizeof(table));
    if ((uintptr_t)table % 16384) return 61;
    for (size_t i = 0; i < sizeof(table); ++i) {
        if (table[i] != 0) return 62;
        table[i] = (uint8_t)(i * 37 + 11);
    }
    for (size_t i = sizeof(table); i > 0; --i)
        if (table[i - 1] != (uint8_t)((i - 1) * 37 + 11)) return 63;
    puts("BSS PASS exit=0");
    return 0;
}
