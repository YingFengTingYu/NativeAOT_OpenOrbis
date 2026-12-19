#include <orbis/libkernel.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// v0.5.4 maps OrbisPthreadMutexattr to a 4-byte musl type. Check whether
// libkernel instead writes a handle the size of a pointer. Use a union to
// allocate space for the entire result, including in the negative test.
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    union {
        OrbisPthreadMutexattr attr;
        uintptr_t handle;
        uint32_t words[2];
    } slot;
    slot.handle = 0;
    slot.words[1] = 0x7d001234;
    if (scePthreadMutexattrInit(&slot.attr)) return 41;
    int upper_changed = slot.words[1] != 0x7d001234;
    printf("MUTEX header=%zu handle=%zu upper_changed=%d\n",
           sizeof(slot.attr), sizeof(slot.handle), upper_changed);
    OrbisPthreadMutex m = {0};
    if (scePthreadMutexattrSettype(&slot.attr, PTHREAD_MUTEX_RECURSIVE) ||
        scePthreadMutexInit(&m, &slot.attr, NULL) ||
        scePthreadMutexattrDestroy(&slot.attr)) return 42;
    if (scePthreadMutexLock(&m) || scePthreadMutexTrylock(&m) ||
        scePthreadMutexUnlock(&m) || scePthreadMutexUnlock(&m) ||
        scePthreadMutexDestroy(&m)) return 43;
    puts("MUTEX recursive PASS exit=0");
    return 0;
}
