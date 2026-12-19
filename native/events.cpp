// A common Orbis event implementation for the GC and the NativeAOT runtime.
#include <orbis/libkernel.h>
#include "common.h"
#include "gcenv.h"

static void checked(int rc)
{
    if (rc) {
        fprintf(stderr, "OpenOrbis event failure 0x%x\n", rc);
        abort();
    }
}

class GCEvent::Impl {
    OrbisPthreadMutex mutex{};
    OrbisPthreadCond condition{};
    bool manual, signaled;
public:
    Impl(bool isManual, bool state) : manual(isManual), signaled(state) {}
    static Impl *Create(bool manual, bool state) {
        auto e = new (nothrow) Impl(manual, state);
        if (!e) return nullptr;
        if (!scePthreadMutexInit(&e->mutex, nullptr, nullptr)) {
            if (!scePthreadCondInit(&e->condition, nullptr, nullptr)) return e;
            checked(scePthreadMutexDestroy(&e->mutex));
        }
        delete e;
        return nullptr;
    }
    void Close() {
        checked(scePthreadCondDestroy(&condition));
        checked(scePthreadMutexDestroy(&mutex));
    }
    void Set(bool value) {
        checked(scePthreadMutexLock(&mutex));
        signaled = value;
        if (value) checked(manual ? scePthreadCondBroadcast(&condition) : scePthreadCondSignal(&condition));
        checked(scePthreadMutexUnlock(&mutex));
    }
    uint32_t Wait(uint32_t timeout) {
        const uint64_t deadline = sceKernelGetProcessTime() + (uint64_t)timeout * 1000;
        checked(scePthreadMutexLock(&mutex));
        while (!signaled) {
            if (timeout == INFINITE) {
                checked(scePthreadCondWait(&condition, &mutex));
                continue;
            }
            uint64_t now = sceKernelGetProcessTime();
            if (now >= deadline) break;
            uint32_t slice = (uint32_t)std::min<uint64_t>(UINT32_MAX, deadline - now);
            int rc = scePthreadCondTimedwait(&condition, &mutex, slice);
            if ((uint32_t)rc != ORBIS_KERNEL_ERROR_ETIMEDOUT) checked(rc);
        }
        auto result = signaled ? WAIT_OBJECT_0 : WAIT_TIMEOUT;
        if (!manual) signaled = false;
        checked(scePthreadMutexUnlock(&mutex));
        return result;
    }
};

GCEvent::GCEvent() : m_impl(nullptr) {}
bool GCEvent::CreateOSManualEventNoThrow(bool s) { return (m_impl = Impl::Create(true, s)) != nullptr; }
bool GCEvent::CreateOSAutoEventNoThrow(bool s) { return (m_impl = Impl::Create(false, s)) != nullptr; }
bool GCEvent::CreateManualEventNoThrow(bool s) { return CreateOSManualEventNoThrow(s); }
bool GCEvent::CreateAutoEventNoThrow(bool s) { return CreateOSAutoEventNoThrow(s); }
void GCEvent::Set() { m_impl->Set(true); }
void GCEvent::Reset() { m_impl->Set(false); }
void GCEvent::CloseEvent() { m_impl->Close(); delete m_impl; m_impl = nullptr; }
uint32_t GCEvent::Wait(uint32_t ms, bool) { return m_impl->Wait(ms); }

HANDLE PalCreateEventW(void *attributes, UInt32_BOOL manual, UInt32_BOOL initial, const WCHAR *name)
{
    if (name || attributes) { errno = ENOTSUP; return INVALID_HANDLE_VALUE; }
    auto e = new (nothrow) GCEvent;
    if (!e) return INVALID_HANDLE_VALUE;
    if (manual ? e->CreateManualEventNoThrow(initial) : e->CreateAutoEventNoThrow(initial)) return e;
    delete e;
    return INVALID_HANDLE_VALUE;
}
UInt32_BOOL PalCloseHandle(HANDLE h)
{
    if (!h || h == INVALID_HANDLE_VALUE) return UInt32_FALSE;
    auto e = static_cast<GCEvent *>(h);
    e->CloseEvent();
    delete e;
    return UInt32_TRUE;
}
UInt32_BOOL PalSetEvent(HANDLE h) { static_cast<GCEvent *>(h)->Set(); return UInt32_TRUE; }
UInt32_BOOL PalResetEvent(HANDLE h) { static_cast<GCEvent *>(h)->Reset(); return UInt32_TRUE; }
uint32_t PalWaitForSingleObjectEx(HANDLE h, uint32_t ms, UInt32_BOOL alertable)
{
    return static_cast<GCEvent *>(h)->Wait(ms, alertable);
}
uint32_t PalCompatibleWaitAny(UInt32_BOOL alertable, uint32_t ms, uint32_t count, HANDLE *h, UInt32_BOOL)
{
    if (count != 1) { errno = ENOTSUP; return WAIT_FAILED; }
    return PalWaitForSingleObjectEx(*h, ms, alertable);
}
HANDLE PalCreateLowMemoryResourceNotification()
{
    // Null signals the finalizer to use a single event, as on upstream Unix.
    errno = ENOTSUP;
    return nullptr;
}
