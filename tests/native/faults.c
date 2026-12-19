#include <limits.h>
#include <stdint.h>
#include <stdio.h>

#ifndef FAULT
#define FAULT 0
#endif

// Match x64 faulting instructions, independent of C undefined behavior.
// This program is a negative control for shadPS4's platform signal bridge.
__attribute__((noinline)) static int divide(int lhs, int rhs)
{
    int quotient, remainder;
    __asm__ volatile("cltd\n\tidivl %3"
                     : "=&a"(quotient), "=&d"(remainder)
                     : "0"(lhs), "r"(rhs) : "cc");
    return quotient;
}
__attribute__((noinline)) static int read_field(uintptr_t target)
{
    int result;
    __asm__ volatile("movl 8(%1), %0" : "=r"(result) : "r"(target) : "memory");
    return result;
}

int main(void)
{
    int values[] = { 4, 8, 12 };
    if (read_field((uintptr_t)values) != 12 || divide(-33, 4) != -8)
        return 10;
    puts("NATIVE non-faulting controls PASS");
    fflush(stdout);
#if FAULT == 1
    puts("NATIVE null load");
    fflush(stdout);
    return read_field(0);
#elif FAULT == 2
    puts("NATIVE division by zero");
    fflush(stdout);
    return divide(42, 0);
#elif FAULT == 3
    puts("NATIVE division overflow");
    fflush(stdout);
    return divide(INT_MIN, -1);
#else
    puts("NATIVE PASS exit=0");
    return 0;
#endif
}
