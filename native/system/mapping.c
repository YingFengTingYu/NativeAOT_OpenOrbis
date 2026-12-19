// File descriptor lifetime, advisory ranges, System.IO.MemoryMappedFiles
// and the NativeAOT frozen heap on OpenOrbis.
#include <orbis/libkernel.h>
#include <stdatomic.h>
#include <sys/mman.h>
#include "mapping.h"
#include "ranges.h"

enum { Page = 16384 };
_Static_assert(PAL_PROT_READ == ORBIS_KERNEL_PROT_CPU_READ &&
               PAL_PROT_WRITE == ORBIS_KERNEL_PROT_CPU_WRITE, "Orbis mapping protections");

typedef struct Backing {
    struct Backing *next;
    int fd, access;
    unsigned views;
    bool closed;
    FileRange *ranges;
    // Only used by process-local memory objects.
    off_t physical;
    size_t capacity;
} Backing;

typedef struct View {
    struct View *next;
    void *address;         // page-aligned view returned to CoreLib
    size_t length;         // includes the hidden prefix for unaligned offsets
    void *allocation;      // full kernel mapping to unmap
    size_t bytes;
    Backing *backing;
    int64_t offset;
    bool anonymous;
} View;

static OrbisPthreadMutex mutex;
static Backing *files;
static View *views;
static int next_id = OrbisMemoryTag;

static void lock(void)
{
    if (scePthreadMutexLock(&mutex)) abort();
}

static void unlock(void)
{
    if (scePthreadMutexUnlock(&mutex)) abort();
}

// Internal helpers return positive errno values. Set errno after unlocking.
static int kernel_error(int rc)
{
    if (!rc) return 0;
    return ((uint32_t)rc >> 16) == 0x8002 ? rc & 0xffff : EIO;
}

static int result(int error)
{
    if (!error) return 0;
    errno = error;
    return -1;
}

static size_t pages(size_t bytes)
{
    return (bytes + Page - 1) & ~(size_t)(Page - 1);
}

static Backing *find_file(int fd)
{
    for (Backing *f = files; f; f = f->next)
        if (f->fd == fd) return f;
    return NULL;
}

static void insert(Backing *f, int fd, int access)
{
    f->fd = fd;
    f->access = access;
    f->next = files;
    files = f;
}

// Orbis has no usable F_GETFL on the pinned emulator. Keep the access mode
// to choose the correct file-mapping protection even for a read-only view
// of a read/write descriptor.
int orbis_track_open(int fd, int access)
{
    Backing *f = calloc(1, sizeof(*f));
    if (!f) {
        sceKernelClose(fd);
        return result(ENOMEM);
    }
    lock();
    insert(f, fd, access);
    unlock();
    return fd;
}

static int release_if_closed(Backing *f)
{
    if (!f->closed || f->views) return 0;
    Backing **link = &files;
    while (*link != f) link = &(*link)->next;
    *link = f->next;
    int rc = 0;
    if (!orbis_memory_id(f->fd)) rc = sceKernelClose(f->fd);
    else if (f->capacity) rc = sceKernelReleaseDirectMemory(f->physical, pages(f->capacity));
    free(f);
    return kernel_error(rc);
}

int orbis_close_file(intptr_t fd)
{
    if (fd < 0 || fd > INT32_MAX) return result(EBADF);
    lock();
    Backing *f = find_file((int)fd);
    int error;
    if (!f) error = orbis_memory_id(fd) ? EBADF : kernel_error(sceKernelClose((int)fd));
    else if (f->closed) error = EBADF;
    else {
        // A mapping may keep the kernel fd alive after the managed close.
        // Advisory locks belong to the file handle, not to any of its views.
        release_ranges(&f->ranges);
        // A view remains valid after its parent file handle is disposed.
        f->closed = true;
        error = release_if_closed(f);
    }
    unlock();
    return result(error);
}

// The pinned emulator returns success from an unimplemented F_SETLK. Track
// cooperating opens in this PAL only. This does not lock out native I/O,
// other processes, or callers that read/write without first requesting a lock.
static int update_ranges(Backing *f, uint64_t start, uint64_t end, int type)
{
    if (!f || f->closed) return EBADF;
    if (orbis_memory_id(f->fd)) return ENOTSUP;
    if ((type == ReadRange && f->access == PAL_O_WRONLY) ||
        (type == WriteRange && f->access == PAL_O_RDONLY)) return EBADF;
    FileStatus self;
    if (SystemNative_FStat(f->fd, &self)) return errno;
    if ((self.Mode & PAL_S_IFMT) != PAL_S_IFREG || !self.Ino) return ENOTSUP;

    if (type != UnlockRange) {
        for (Backing *other = files; other; other = other->next) {
            if (other == f || !range_conflicts(other->ranges, start, end, type)) continue;
            // shadPS4 can reopen a descriptor when renaming. Query the
            // current identity rather than caching a path or stale inode.
            FileStatus status;
            if (SystemNative_FStat(other->fd, &status)) return errno;
            if (status.Dev == self.Dev && status.Ino == self.Ino) return EAGAIN;
        }
    }
    return replace_range(&f->ranges, start, end, type);
}

int32_t SystemNative_LockFileRegion(intptr_t fd, int64_t offset, int64_t length, int16_t type)
{
    if (fd < 0 || fd > INT32_MAX) return result(EBADF);
    if (offset < 0 || length < 0 || type < ReadRange || type > UnlockRange) return result(EINVAL);
    if (length && length - 1 > INT64_MAX - offset) return result(EOVERFLOW);
    // Zero length includes all subsequent file growth.
    uint64_t end = length ? (uint64_t)offset + (uint64_t)length : UINT64_MAX;
    lock();
    int error = update_ranges(find_file((int)fd), (uint64_t)offset, end, type);
    unlock();
    return result(error);
}

// The .NET Unix implementation creates an anonymous memory object, sizes it
// once with ftruncate and maps one or more views. Back it with real direct
// memory. Its name is diagnostic only, never a path or a shared namespace.
int32_t SystemNative_IsMemfdSupported(void) { return 1; }

intptr_t SystemNative_MemfdCreate(const char *name, int32_t isReadonly)
{
    if (!name) return result(EFAULT);
    if (isReadonly != 0 && isReadonly != 1) return result(EINVAL);
    Backing *f = calloc(1, sizeof(*f));
    if (!f) return result(ENOMEM);
    lock();
    int fd;
    do {
        fd = next_id++;
        if (!orbis_memory_id(next_id)) next_id = OrbisMemoryTag;
    } while (find_file(fd));
    insert(f, fd, isReadonly ? PAL_O_RDONLY : PAL_O_RDWR);
    unlock();
    return fd;
}

int orbis_memory_stat(int fd, FileStatus *out)
{
    if (!out) return result(EFAULT);
    lock();
    Backing *f = find_file(fd);
    int error = !f || f->closed ? EBADF : 0;
    if (!error) *out = (FileStatus) {
        .Mode = PAL_S_IFREG | (f->access == PAL_O_RDONLY ? 0400 : 0600),
        .Size = (int64_t)f->capacity, .Ino = fd, .HardLinkCount = 1
    };
    unlock();
    return result(error);
}

static int initialize_memory(Backing *f, size_t capacity)
{
    if (capacity == f->capacity) return 0;
    if (f->capacity) return ENOTSUP;
    size_t bytes = pages(capacity);
    size_t limit = sceKernelGetDirectMemorySize();
    if (bytes > limit) return ENOMEM;
    int error = kernel_error(sceKernelAllocateDirectMemory(0, limit, bytes, Page,
                                                           ORBIS_KERNEL_WB_ONION, &f->physical));
    if (error) return error;
    void *base = NULL;
    error = kernel_error(sceKernelMapDirectMemory(&base, bytes, ORBIS_KERNEL_PROT_CPU_RW,
                                                  0, f->physical, Page));
    if (error) {
        if (sceKernelReleaseDirectMemory(f->physical, bytes)) abort();
        return error;
    }
    // Physical pages can contain data from a previous owner.
    memset(base, 0, bytes);
    if (sceKernelMunmap(base, bytes)) abort();
    f->capacity = capacity;
    return 0;
}

int orbis_memory_resize(int fd, int64_t capacity)
{
    if (capacity < 0) return result(EINVAL);
    lock();
    Backing *f = find_file(fd);
    int error = !f || f->closed ? EBADF : initialize_memory(f, (size_t)capacity);
    unlock();
    return result(error);
}

static int read_at(int fd, void *destination, size_t length, int64_t offset)
{
    for (size_t at = 0; at < length; ) {
        int count = length - at > INT32_MAX ? INT32_MAX : (int)(length - at);
        int n = SystemNative_PRead(fd, (uint8_t *)destination + at, count, offset + (int64_t)at);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return n ? errno : EIO;
        at += (size_t)n;
    }
    return 0;
}

// shadPS4 does not implement MAP_PRIVATE copy-on-write for files. Materialize
// the private copy eagerly so writes can never reach the source.
static int private_view(View *v, Backing *f, int protection)
{
    int error = kernel_error(sceKernelMapFlexibleMemory(&v->allocation, v->bytes,
                                                        ORBIS_KERNEL_PROT_CPU_RW, 0));
    if (error) return error;
    v->address = v->allocation;
    if (orbis_memory_id(f->fd)) {
        void *source = NULL;
        size_t bytes = pages(f->capacity);
        error = kernel_error(sceKernelMapDirectMemory(&source, bytes, PAL_PROT_READ, 0, f->physical, Page));
        if (!error) {
            memcpy(v->address, (uint8_t *)source + v->offset, v->length);
            if (sceKernelMunmap(source, bytes)) abort();
        }
    } else {
        error = read_at(f->fd, v->address, v->length, v->offset);
    }
    if (error) return error;
    memset((uint8_t *)v->address + v->length, 0, v->bytes - v->length);
    if (!(protection & PAL_PROT_WRITE))
        return kernel_error(sceKernelMprotect(v->address, v->bytes, protection));
    return 0;
}

static int shared_view(View *v, Backing *f, int protection, size_t remaining)
{
    if ((protection & PAL_PROT_WRITE) && f->access != PAL_O_RDWR) return EACCES;
    int error;
    if (orbis_memory_id(f->fd)) {
        // Aliasing subranges can split the emulator's physical allocation.
        // Use a full alias for every view, then expose only the requested slice.
        v->bytes = pages(f->capacity);
        error = kernel_error(sceKernelMapDirectMemory(&v->allocation, v->bytes, protection,
                                                      0, f->physical, Page));
        if (error) return error;
        v->address = (uint8_t *)v->allocation + v->offset;
    } else {
        bool writable = f->access == PAL_O_RDWR;
        // The Windows backend rounds the view up before mapping the OS file.
        // Mapping a writable page beyond EOF can terminate the emulator.
        if (writable && v->bytes > remaining) return ENOTSUP;
        // Read-only mappings use Win32 ReadFile, whose count is a DWORD.
        if (!writable && v->bytes > UINT32_MAX) return EOVERFLOW;
        int prot = writable ? ORBIS_KERNEL_PROT_CPU_RW : PAL_PROT_READ;
        int64_t cursor = SystemNative_LSeek(f->fd, 0, PAL_SEEK_CUR);
        if (cursor < 0) return errno;
        if (writable && SystemNative_FSync(f->fd)) return errno;
        error = kernel_error(sceKernelMmap(NULL, v->length, prot, MAP_SHARED, f->fd,
                                           v->offset, &v->allocation));
        if (error) return error;
        v->address = v->allocation;
        // Some Windows read-only mappings move the file cursor to the offset.
        if (SystemNative_LSeek(f->fd, 0, PAL_SEEK_CUR) != cursor &&
            SystemNative_LSeek(f->fd, cursor, PAL_SEEK_SET) != cursor) return EIO;
        if (writable && !(protection & PAL_PROT_WRITE)) {
            error = kernel_error(sceKernelMprotect(v->address, v->bytes, PAL_PROT_READ));
            if (error) return error;
        }
    }
    v->backing = f;
    ++f->views;
    return 0;
}

static int map_view(View *v, intptr_t fd, int protection, int flags)
{
    if (flags & PAL_MAP_ANONYMOUS) {
        if (fd != -1 || v->offset) return EINVAL;
        // FrozenObjectHeapManager reserves PROT_NONE then commits in chunks.
        v->anonymous = true;
        int error = kernel_error(sceKernelMapFlexibleMemory(&v->allocation, v->bytes, protection, 0));
        v->address = v->allocation;
        return error;
    }
    if (!protection) return ENOTSUP;
    if (fd < 0 || fd > INT32_MAX) return EBADF;
    Backing *f = find_file((int)fd);
    if (!f || f->closed) return EBADF;
    if (f->access == PAL_O_WRONLY) return EACCES;
    int64_t size = (int64_t)f->capacity;
    if (!orbis_memory_id(fd)) {
        FileStatus status;
        if (SystemNative_FStat(fd, &status)) return errno;
        if ((status.Mode & PAL_S_IFMT) != PAL_S_IFREG) return ENODEV;
        size = status.Size;
    }
    if (v->offset > size || v->length > (uint64_t)(size - v->offset)) return EINVAL;
    return flags & PAL_MAP_PRIVATE ? private_view(v, f, protection) :
        shared_view(v, f, protection, (size_t)(size - v->offset));
}

void *SystemNative_MMap(void *address, uint64_t length, int32_t protection, int32_t flags,
                        intptr_t fd, int64_t offset)
{
    int sharing = flags & (PAL_MAP_PRIVATE | PAL_MAP_SHARED);
    if (address || (protection & ~(PAL_PROT_READ | PAL_PROT_WRITE)) ||
        (flags & ~(PAL_MAP_PRIVATE | PAL_MAP_SHARED | PAL_MAP_ANONYMOUS))) {
        errno = ENOTSUP;
        return NULL;
    }
    if ((sharing != PAL_MAP_PRIVATE && sharing != PAL_MAP_SHARED) || offset < 0 || offset % Page ||
        !length || length > INT64_MAX) {
        errno = EINVAL;
        return NULL;
    }
    View *v = calloc(1, sizeof(*v));
    if (!v) return NULL;
    v->bytes = pages(length);
    v->length = length;
    v->offset = offset;
    lock();
    int error = map_view(v, fd, protection, flags);
    if (!error) {
        v->next = views;
        views = v;
        address = v->address;
    } else {
        if (v->allocation && sceKernelMunmap(v->allocation, v->bytes)) abort();
        free(v);
    }
    unlock();
    if (error) errno = error;
    return address;
}

int32_t SystemNative_MProtect(void *address, uint64_t length, int32_t protection)
{
    if (protection & ~(PAL_PROT_READ | PAL_PROT_WRITE)) return result(ENOTSUP);
    if (!address || (uintptr_t)address % Page || !length || length > INT64_MAX) return result(EINVAL);
    lock();
    int error = EINVAL;
    for (View *v = views; v; v = v->next) {
        size_t start = (uintptr_t)address - (uintptr_t)v->address;
        if (start >= v->length || length > v->length - start) continue;
        error = v->anonymous ? kernel_error(sceKernelMprotect(address, pages(length), protection)) : ENOTSUP;
        break;
    }
    unlock();
    return result(error);
}

static int flush(View *v)
{
    // Anonymous and private views have no file writes to persist.
    atomic_thread_fence(memory_order_seq_cst);
    Backing *f = v->backing;
    if (!f || orbis_memory_id(f->fd) || f->access == PAL_O_RDONLY) return 0;
    if (SystemNative_FSync(f->fd)) return errno;
    // shadPS4's msync is a stub. Require actual visibility through the file
    // interface, including the hidden prefix of an unaligned .NET view.
    uint8_t buffer[8192];
    for (size_t at = 0; at < v->length; ) {
        size_t count = v->length - at;
        if (count > sizeof(buffer)) count = sizeof(buffer);
        int error = read_at(f->fd, buffer, count, v->offset + (int64_t)at);
        if (error) return error;
        if (memcmp(buffer, (uint8_t *)v->address + at, count)) return EIO;
        at += count;
    }
    return 0;
}

int32_t SystemNative_MSync(void *address, uint64_t length, int32_t flags)
{
    if (!address || (uintptr_t)address % Page || !length) return result(EINVAL);
    if ((flags & ~PAL_MS_INVALIDATE) != PAL_MS_SYNC) return result(ENOTSUP);
    lock();
    int error = EINVAL;
    for (View *v = views; v; v = v->next) {
        if (v->address == address && length <= v->length) {
            error = flush(v);
            break;
        }
    }
    unlock();
    return result(error);
}

int32_t SystemNative_MUnmap(void *address, uint64_t length)
{
    if (!address || (uintptr_t)address % Page) return result(EINVAL);
    lock();
    View **link = &views;
    while (*link && (*link)->address != address) link = &(*link)->next;
    View *v = *link;
    int error = EINVAL;
    // A zero-length MMF view at EOF uses a one-byte anonymous reservation.
    if (v && (v->length == length || (v->anonymous && !length && v->length == 1))) {
        error = kernel_error(sceKernelMunmap(v->allocation, v->bytes));
        if (!error) {
            *link = v->next;
            if (v->backing) {
                --v->backing->views;
                error = release_if_closed(v->backing);
            }
            free(v);
        }
    }
    unlock();
    return result(error);
}
