#include <orbis/libkernel.h>
#include <stdatomic.h>
#include <stdio.h>

// The worker borrows no data from the main thread's stack.
static atomic_int ready;
#if WAIT_RENAME_ONLY
static atomic_int named;
#endif
#if USE_TLS
static _Thread_local volatile long state[61];
__attribute__((noinline)) volatile long *local_state(void) { return state; }
#endif

static void *worker(void *unused) {
    (void)unused;
    // Widen the startup window equally in the early-exit and handshake cases.
    int error = 0;
#if !WAIT_RENAME_ONLY && DELAY_US
    error = sceKernelUsleep(DELAY_US);
#endif
    if (!error) error = scePthreadRename(scePthreadSelf(), ".NET Finalizer");
#if WAIT_RENAME_ONLY
    atomic_store_explicit(&named, error ? -1 : 1, memory_order_release);
#if DELAY_US
    if (!error) error = sceKernelUsleep(DELAY_US);
#endif
#endif
#if USE_TLS
    if (!error) {
        volatile long *s = local_state();
        if (s[60] != 0) error = 41;
        s[60] = 72;
        if (s[60] != 72) error = 42;
    }
#endif
    atomic_store_explicit(&ready, error ? -1 : 1, memory_order_release);
    sceKernelUsleep(500000);
    return NULL;
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
#if PREWARM
    volatile long *s = local_state();
    if (s[60] != 0) return 30;
    s[60] = 15;
#endif
    OrbisPthreadAttr attr;
    OrbisPthread thread;
    if (scePthreadAttrInit(&attr)) return 31;
    int rc = scePthreadAttrSetdetachstate(&attr, ORBIS_PTHREAD_CREATE_DETACHED);
    if (!rc) rc = scePthreadAttrSetstacksize(&attr, 2 * 1024 * 1024);
    if (!rc) rc = scePthreadCreate(&thread, &attr, worker, NULL, "dotnet");
    if (scePthreadAttrDestroy(&attr) || rc) return 32;
#if WAIT_RENAME_ONLY
    for (int n = 0; !atomic_load_explicit(&named, memory_order_acquire); n++) {
        if (n >= 10000 || sceKernelUsleep(100)) return 33;
    }
    if (atomic_load_explicit(&named, memory_order_acquire) < 0) return 35;
#elif WAIT_FOR_TLS
    for (int n = 0; !atomic_load_explicit(&ready, memory_order_acquire); n++) {
        if (n >= 10000 || sceKernelUsleep(100)) return 33;
    }
#endif
    int status = atomic_load_explicit(&ready, memory_order_acquire);
    if (status < 0 || (WAIT_FOR_TLS && status != 1)) return 34;
    printf("FINALIZER wait=%d tls=%d delay_us=%d named_wait=%d prewarm=%d ready=%d exit=0\n",
           WAIT_FOR_TLS, USE_TLS, DELAY_US, WAIT_RENAME_ONLY, PREWARM, status);
    return 0;
}
