// Extra System.Native bindings used by WindEngine and the Flipside client.
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "pal_process.h"

void SystemNative_SysLog(SysLogPriority priority, const char *message, const char *arg1)
{
    // DebugProvider.Unix writes "%s" and one UTF-8 argument. Send that to
    // the guest's diagnostic TTY without treating user text as a format.
    if (!message || strcmp(message, "%s") || !arg1) {
        fputs("OpenOrbis System.Native: unsupported syslog format\n", stderr);
        fflush(stderr);
        errno = EINVAL;
        return;
    }
    fprintf(stderr, "[syslog:%d] %s\n", (int)priority, arg1);
    fflush(stderr);
}

#include <orbis/libkernel.h>
#include "pal_io.h"
#include "socket_io.h"
#include "pal_dynamicload.h"

static int unsupported(void)
{
    errno = ENOTSUP;
    return -1;
}

static int permission_result(int32_t rc)
{
    if (!rc) return 0;
    errno = ((uint32_t)rc >> 16) == 0x8002 ? rc & 0xffff : EIO;
    return -1;
}

// A writable shadPS4 Windows mount can acknowledge chmod while continuing
// to expose mode 0777. Do not report a permission change we cannot observe.
static int verify_permissions(const char *path, intptr_t fd, int32_t mode)
{
    FileStatus status;
    if (path ? SystemNative_Stat(path, &status) : SystemNative_FStat(fd, &status)) return -1;
    return ((status.Mode ^ mode) & 07777) ? unsupported() : 0;
}

int32_t SystemNative_ChMod(const char *path, int32_t mode)
{
    char full[256];
    if (!path || !*path) {
        errno = path ? ENOENT : EFAULT;
        return -1;
    }
    if (*path != '/') {
        char cwd[sizeof(full)];
        if (!SystemNative_GetCwd(cwd, (int32_t)sizeof(cwd))) return -1;
        int n = snprintf(full, sizeof(full), "%s/%s", cwd, path);
        if (n < 0 || (size_t)n >= sizeof(full)) {
            errno = ENAMETOOLONG;
            return -1;
        }
        path = full;
    }
    if (permission_result(sceKernelChmod(path, (OrbisKernelMode)mode))) return -1;
    return verify_permissions(path, -1, mode);
}

int32_t SystemNative_FChMod(intptr_t fd, int32_t mode)
{
    if (permission_result(sceKernelFchmod((int)fd, (OrbisKernelMode)mode))) return -1;
    return verify_permissions(NULL, fd, mode);
}

// Direct P/Invoke targets are resolved by ld.lld. A missing native dependency
// must fail through the NativeLibrary.TryLoad/Load and DllImport contracts.
void *SystemNative_LoadLibrary(const char *filename)
{
    (void)filename;
    errno = ENOTSUP;
    return NULL;
}

void *SystemNative_GetLoadLibraryError(void)
{
    static char message[] =
        "OpenOrbis does not support dlopen/dlsym. Use __Internal and link the native module at publish time.";
    return message;
}

void *SystemNative_GetProcAddress(void *handle, const char *symbol)
{
    (void)handle; (void)symbol;
    errno = ENOTSUP;
    return NULL;
}

void *SystemNative_GetDefaultSearchOrderPseudoHandle(void)
{
    errno = ENOTSUP;
    return NULL;
}

void SystemNative_FreeLibrary(void *handle)
{
    (void)handle;
    fputs("OpenOrbis System.Native: dynamic library unload is unsupported\n", stderr);
    fflush(stderr);
    errno = ENOTSUP;
}

// The guest only has private anonymous mappings, with no POSIX shared-memory
// namespace. Do not call shadPS4's unimplemented msync or fcntl entrypoints.
int32_t SystemNative_IsMemfdSupported(void) { return 0; }

intptr_t SystemNative_MemfdCreate(const char *name, int32_t isReadonly)
{
    (void)name; (void)isReadonly;
    return unsupported();
}

intptr_t SystemNative_ShmOpen(const char *name, int32_t flags, int32_t mode)
{
    (void)name; (void)flags; (void)mode;
    return unsupported();
}

int32_t SystemNative_ShmUnlink(const char *name)
{
    (void)name;
    return unsupported();
}

int32_t SystemNative_MAdvise(void *address, uint64_t length, int32_t advice)
{
    (void)address; (void)length; (void)advice;
    return unsupported();
}

int32_t SystemNative_MSync(void *address, uint64_t length, int32_t flags)
{
    (void)address; (void)length; (void)flags;
    return unsupported();
}

int32_t SystemNative_FcntlGetFD(intptr_t fd)
{
    (void)fd;
    return unsupported();
}

int32_t SystemNative_FcntlSetFD(intptr_t fd, int32_t flags)
{
    (void)fd; (void)flags;
    return unsupported();
}

int32_t SystemNative_FcntlSetIsNonBlocking(intptr_t fd, int32_t isNonBlocking)
{
    if (is_socket_id(fd)) return atomic_load(&orbis_socket_ops)->blocking(fd, &isNonBlocking, 1);
    return unsupported();
}
