#include <orbis/libkernel.h>
#include <strings.h>
#include <unistd.h>
#include "common.h"
#include "gcenv.h"
#include "gcenv.ee.h"
#include "gcconfig.h"
#include "PalCreateDump.h"
#include <minipal/thread.h>

extern "C" int32_t SystemNative_CreateThread(uintptr_t, void *(*)(void *), void *);
extern "C" char __text_start[], __orbis_image_end[];
static OrbisPthreadKey detachKey;
uint32_t g_RhNumberOfProcessors;

void PalPrintFatalError(const char *text)
{
    sceKernelWrite(STDERR_FILENO, text, strlen(text));
}
void RhFailFast()
{
    PalPrintFatalError("OpenOrbis: NativeAOT fail-fast\n");
    abort();
}
void PalCreateCrashDumpIfEnabled(void *)
{
    PalPrintFatalError("OpenOrbis: native crash dumps are not supported\n");
}

static bool readStack(OrbisPthreadAttr *attr, void **low, void **high)
{
    size_t size;
    if (scePthreadAttrGetstack(attr, low, &size) || size == 0) return false;
    *high = (char *)*low + size;
    return true;
}

bool PalGetMaximumStackBounds(void **low, void **high)
{
    OrbisPthreadAttr attr;
    if (scePthreadAttrInit(&attr)) return false;
    bool ok = !scePthreadAttrGet(scePthreadSelf(), &attr) && readStack(&attr, low, high);
    return !scePthreadAttrDestroy(&attr) && ok;
}

bool PalInit()
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    OrbisPthreadAttr attr;
    uint64_t mask = 0;
    if (scePthreadAttrInit(&attr)) return false;
    bool ok = !scePthreadAttrGet(scePthreadSelf(), &attr) && !scePthreadAttrGetaffinity(&attr, &mask);
    if (scePthreadAttrDestroy(&attr) || !ok || !mask) return false;
    // shadPS4 can report UINT64_MAX. Limit it to the application's CPU set.
    mask &= sceKernelGetCpumode() == 5 ? 0x7full : 0x3full;
    if (!mask) return false;
    g_RhNumberOfProcessors = __builtin_popcountll(mask);
    GCConfig::Initialize();
    return GCToOSInterface::Initialize() && !scePthreadKeyCreate(&detachKey, RuntimeThreadShutdown);
}

void PalAttachThread(void *thread)
{
    // The NativeAOT Thread itself lives in ELF TLS. Only the detach notification
    // goes through a key, so it also runs for native threads entering managed code.
    if (scePthreadGetspecific(detachKey) || scePthreadSetspecific(detachKey, thread))
        RhFailFast();
}

uint64_t PalGetCurrentOSThreadId() { return minipal_get_current_thread_id(); }
int32_t PalGetProcessCpuCount() { return g_RhNumberOfProcessors; }
bool PalSetCurrentThreadName(const char *name) { return !minipal_set_thread_name(scePthreadSelf(), name); }
void PalSleep(uint32_t ms) { minipal_sleep(ms); }
UInt32_BOOL PalSwitchToThread() { return minipal_switch_to_thread(0); }
UInt32_BOOL PalAreShadowStacksEnabled() { return UInt32_FALSE; }
HijackFunc *PalGetHijackTarget(HijackFunc *target) { return target; }

struct StartData { BackgroundCallback callback; void *context; };
static void *startThread(void *data)
{
    auto args = *static_cast<StartData *>(data);
    delete static_cast<StartData *>(data);
    return reinterpret_cast<void *>((uintptr_t)args.callback(args.context));
}
static bool start(BackgroundCallback callback, void *context)
{
    auto args = new (nothrow) StartData{callback, context};
    if (!args) return false;
    if (SystemNative_CreateThread(0, startThread, args)) return true;
    delete args;
    return false;
}
bool PalStartFinalizerThread(BackgroundCallback cb, void *context) { return start(cb, context); }
bool PalStartBackgroundGCThread(BackgroundCallback cb, void *context) { return start(cb, context); }

HANDLE PalGetModuleHandleFromPointer(void *address, bool)
{
    uintptr_t p = reinterpret_cast<uintptr_t>(address);
    if (p >= (uintptr_t)__text_start && p < (uintptr_t)__orbis_image_end)
        return __text_start;
    return nullptr;
}
int32_t PalGetModuleFileName(const TCHAR **out, HANDLE module)
{
    constexpr char path[] = "/app0/eboot.bin";
    if (module && module != __text_start) { *out = nullptr; return 0; }
    *out = "/app0/eboot.bin";
    return sizeof(path) - 1;
}
uint32_t PalGetEnvironmentVariable(const char *key, char *dst, uint32_t capacity)
{
    const char *value = getenv(key);
    if (!value) return 0;
    size_t n = strlen(value);
    if (n >= UINT32_MAX) return 0;
    if (capacity <= n) return n + 1;
    memcpy(dst, value, n + 1);
    return n;
}
int32_t _stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
char *PalCopyTCharAsChar(const TCHAR *src)
{
    size_t size = strlen(src) + 1;
    char *result = new (nothrow) char[size];
    if (result) memcpy(result, src, size);
    return result;
}
extern "C" int orbis_log(const char *line) { return puts(line); }
extern "C" int orbis_call(int (*callback)(int), int value) { return callback(value) + 1; }
