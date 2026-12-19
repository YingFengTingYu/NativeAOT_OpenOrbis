#include <stdio.h>

static volatile int sequence;
struct Check {
    Check(int n) { sequence = sequence * 10 + n; }
};
static Check a(1), b(2);
int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    printf("CTOR sequence=%d\n", sequence);
    if (sequence != 12) return 51;
    puts("CTOR PASS exit=0");
    return 0;
}
