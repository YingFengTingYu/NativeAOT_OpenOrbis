// Extra System.Native bindings used by WindEngine and the Flipside client.
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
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
#include <elf.h>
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

// Only application-owned homebrew PRXs may be loaded at run time. SDK modules
// and __Internal imports remain resolved by ld.lld at publish time.
#define APP_PREFIX "/app0/"
enum { ModulePathLength = 255 };

typedef struct AppModule {
    struct AppModule *next;
    int32_t id;
} AppModule;

static OrbisPthreadMutex module_lock;
static AppModule *modules;
static _Thread_local char load_error[160];

static void *module_error(int error, const char *reason, int32_t status)
{
    snprintf(load_error, sizeof(load_error), "OpenOrbis: %s (0x%08x)", reason, (unsigned)status);
    errno = error;
    return NULL;
}

static void *kernel_module_error(const char *reason, int32_t status)
{
    int error = ((uint32_t)status >> 16) == 0x8002 ? status & 0xffff : EIO;
    return module_error(error, reason, status);
}

static int module_path(const char *name, char output[ModulePathLength + 1])
{
    if (!name) return EFAULT;
    if (!strncmp(name, APP_PREFIX, sizeof(APP_PREFIX) - 1)) name += sizeof(APP_PREFIX) - 1;
    size_t n = strnlen(name, ModulePathLength + 1);
    if (n > ModulePathLength - (sizeof(APP_PREFIX) - 1)) return ENAMETOOLONG;
    if (n <= 4 || strcmp(name + n - 4, ".prx")) return ENOTSUP;
    // Match the package's slash-separated namespace. Forbid absolute paths
    // outside the application, traversal, empty segments and device syntax.
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)name[i];
        if ((i == 0 || name[i-1] == '/') && (c == '.' || c == '/')) return EINVAL;
        if (c == '/' && i && name[i-1] == '.') return EINVAL;
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
              c == '-' || c == '_' || c == '.' || c == '/')) return EINVAL;
    }
    memcpy(output, APP_PREFIX, sizeof(APP_PREFIX) - 1);
    memcpy(output + sizeof(APP_PREFIX) - 1, name, n + 1);
    return 0;
}

// The SDL emulator can terminate when asked to start a resource renamed
// to .prx. Reject common packaging mistakes before entering the loader.
// This is a format check, not an authenticity check. Ship trusted code only.
static int check_module(const char *path)
{
    intptr_t fd = SystemNative_Open(path, PAL_O_RDONLY | PAL_O_CLOEXEC, 0);
    if (fd < 0) return errno;
    FileStatus status;
    int error = SystemNative_FStat(fd, &status) ? errno : 0;
    uint8_t self[32];
    Elf64_Ehdr elf;
    if (!error && ((status.Mode & PAL_S_IFMT) != PAL_S_IFREG ||
                   SystemNative_PRead(fd, self, sizeof(self), 0) != sizeof(self)))
        error = ENOEXEC;
    if (!error) {
        uint32_t magic;
        uint64_t size;
        uint16_t segments;
        memcpy(&magic, self, 4);
        memcpy(&size, self + 16, 8);
        memcpy(&segments, self + 24, 2);
        int64_t offset = 32 + 32 * segments;
        if (magic != 0x1d3d154f || size != (uint64_t)status.Size || !segments ||
            size < (uint64_t)offset + sizeof(elf) ||
            SystemNative_PRead(fd, &elf, sizeof(elf), offset) != sizeof(elf) ||
            memcmp(elf.e_ident, ELFMAG, SELFMAG) || elf.e_ident[EI_CLASS] != ELFCLASS64 ||
            elf.e_ident[EI_DATA] != ELFDATA2LSB || elf.e_machine != EM_X86_64 ||
            elf.e_type != 0xfe18 || elf.e_ehsize != sizeof(elf) || !elf.e_phnum ||
            elf.e_phentsize != sizeof(Elf64_Phdr) || elf.e_phoff != sizeof(elf) ||
            (uint64_t)offset + sizeof(elf) + elf.e_phnum * sizeof(Elf64_Phdr) > size)
            error = ENOEXEC;
    }
    if (SystemNative_Close(fd) && !error) error = errno;
    return error;
}

static AppModule **find_module(void *handle)
{
    AppModule **link = &modules;
    while (*link && *link != handle) link = &(*link)->next;
    return link;
}

void *SystemNative_LoadLibrary(const char *filename)
{
    char path[ModulePathLength + 1];
    int error = module_path(filename, path);
    if (error) return module_error(error, "expected a packaged .prx under /app0", error);
    error = check_module(path);
    if (error) return module_error(error, "cannot open a valid OpenOrbis PRX", error);
    AppModule *module = malloc(sizeof(*module));
    if (!module) return module_error(ENOMEM, "cannot allocate module handle", ENOMEM);
    // Do not hold a lock while calling the PRX entry point. Each successful
    // start acquires a separate logical handle and a matching stop request.
    int32_t result = 0;
    int32_t id = (int32_t)sceKernelLoadStartModule(path, 0, NULL, 0, NULL, &result);
    if (id < 0) {
        free(module);
        return kernel_module_error("sceKernelLoadStartModule failed", id);
    }
    if (result < 0) {
        int32_t stopped;
        sceKernelStopUnloadModule(id, 0, NULL, 0, NULL, &stopped);
        free(module);
        return module_error(ENOEXEC, "PRX initialization failed", result);
    }
    module->id = id;
    if (scePthreadMutexLock(&module_lock)) abort();
    module->next = modules;
    modules = module;
    if (scePthreadMutexUnlock(&module_lock)) abort();
    load_error[0] = 0;
    return module;
}

void *SystemNative_GetLoadLibraryError(void)
{
    return *load_error ? load_error : NULL;
}

void *SystemNative_GetProcAddress(void *handle, const char *symbol)
{
    if (!handle || !symbol || !*symbol)
        return module_error(EINVAL, "invalid PRX handle or symbol", EINVAL);
    void *address = NULL;
    if (scePthreadMutexLock(&module_lock)) abort();
    AppModule *module = *find_module(handle);
    int32_t rc = module ? sceKernelDlsym(module->id, symbol, &address) : 0;
    if (scePthreadMutexUnlock(&module_lock)) abort();
    if (!module) return module_error(EBADF, "unknown PRX handle", EBADF);
    if (rc) return kernel_module_error("sceKernelDlsym failed", rc);
    if (!address) return module_error(ENOENT, "empty symbol address", ENOENT);
    load_error[0] = 0;
    return address;
}

void *SystemNative_GetDefaultSearchOrderPseudoHandle(void)
{
    return module_error(ENOTSUP, "global symbol search is unavailable", ENOTSUP);
}

void SystemNative_FreeLibrary(void *handle)
{
    if (scePthreadMutexLock(&module_lock)) abort();
    AppModule **link = find_module(handle);
    AppModule *module = *link;
    if (module) *link = module->next;
    if (scePthreadMutexUnlock(&module_lock)) abort();
    if (!module) {
        module_error(EBADF, "unknown PRX handle", EBADF);
    } else {
        int32_t result = 0;
        int32_t rc = sceKernelStopUnloadModule(module->id, 0, NULL, 0, NULL, &result);
        free(module);
        if (!rc && result >= 0) return;
        if (rc) kernel_module_error("sceKernelStopUnloadModule failed", rc);
        else module_error(EIO, "PRX termination failed", result);
    }
    // The CoreLib FreeLibrary ABI has no error return. Keep a diagnostic for
    // native callers and log failed unloads, including failed module stops.
    int saved = errno;
    fprintf(stderr, "%s\n", load_error);
    fflush(stderr);
    errno = saved;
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
