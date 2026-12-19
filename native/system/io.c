// File and redirected-console backend for the .NET System.Native Unix ABI.
// The executable and its assets live under /app0. Other writable mounts must
// be opened by absolute guest path (e.g. /temp for the shadPS4 tests).
#include <orbis/libkernel.h>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#include "pal_io.h"
#include "pal_random.h"
#include "pal_time.h"
#include "pal_console.h"
#include "pal_signal.h"
#include "pal_process.h"
#include "pal_uid.h"
#include "pal_string.c"
#include "socket_io.h"
#include "mapping.h"

_Atomic(const OrbisSocketOps *) orbis_socket_ops;

#define APP_ROOT "/app0"
enum { MaxPathBytes = 255 };

static int fail(int err)
{
    errno = err;
    return -1;
}

// sceKernel* reports 0x8002xxxx rather than POSIX -1/errno. The SDK declares
// read/write as size_t, but libkernel returns a signed 64-bit byte count.
static int64_t io_result(int64_t value)
{
    if (value >= 0)
        return value;
    return fail((uint32_t)value >> 16 == 0x8002 ? (int)value & 0xffff : EIO);
}

static const char *guest_path(const char *path, char scratch[MaxPathBytes + 1])
{
    if (!path || !*path) {
        errno = path ? ENOENT : EFAULT;
        return NULL;
    }
    const size_t prefix = path[0] == '/' ? 0 : sizeof(APP_ROOT "/") - 1;
    size_t n = strnlen(path, MaxPathBytes + 1);
    if (n + prefix > MaxPathBytes) {
        errno = ENAMETOOLONG;
        return NULL;
    }
    if (!prefix)
        return path;
    memcpy(scratch, APP_ROOT "/", prefix);
    memcpy(scratch + prefix, path, n + 1);
    return scratch;
}

// SDK 0.5.4's mode_t is 32 bits. The PS4 stat wire format has 16-bit mode
// and link count. Access the SDK-provided output buffer through that layout.
typedef struct {
    uint32_t device, inode;
    uint16_t mode, links;
    uint32_t uid, gid, rdev;
    struct timespec atime, mtime, ctime;
    int64_t size, blocks;
    uint32_t blksize, flags, generation, spare;
    struct timespec birth;
} GuestStat;

_Static_assert(offsetof(GuestStat, mode) == 8 && offsetof(GuestStat, size) == 72 &&
               offsetof(GuestStat, birth) == 104 && sizeof(GuestStat) == 120, "PS4 stat ABI");

static int read_status(const char *path, int fd, FileStatus *out)
{
    union { OrbisKernelStat sdk; GuestStat guest; } st = {0};
    int rc = path ? sceKernelStat(path, &st.sdk) : sceKernelFstat(fd, &st.sdk);
    if (io_result(rc) < 0)
        return -1;
    const GuestStat *s = &st.guest;
    *out = (FileStatus) {
        .Flags = (s->birth.tv_sec || s->birth.tv_nsec) ? FILESTATUS_FLAGS_HAS_BIRTHTIME : 0,
        .Mode = s->mode, .Uid = s->uid, .Gid = s->gid, .Size = s->size,
        .ATime = s->atime.tv_sec, .ATimeNsec = s->atime.tv_nsec,
        .MTime = s->mtime.tv_sec, .MTimeNsec = s->mtime.tv_nsec,
        .CTime = s->ctime.tv_sec, .CTimeNsec = s->ctime.tv_nsec,
        .BirthTime = s->birth.tv_sec, .BirthTimeNsec = s->birth.tv_nsec,
        .Dev = s->device, .RDev = s->rdev, .Ino = s->inode,
        .UserFlags = s->flags, .HardLinkCount = s->links
    };
    return 0;
}

int32_t SystemNative_FStat(intptr_t fd, FileStatus *out)
{
    if (orbis_memory_id(fd)) return orbis_memory_stat((int)fd, out);
    return read_status(NULL, (int)fd, out);
}

int32_t SystemNative_Stat(const char *path, FileStatus *out)
{
    char buffer[MaxPathBytes + 1];
    path = guest_path(path, buffer);
    return path ? read_status(path, -1, out) : -1;
}

int32_t SystemNative_LStat(const char *path, FileStatus *out)
{
    // The supported guest mounts have no symbolic links. OpenOrbis libc's
    // lstat delegates to an unimplemented fstatat. Use libkernel directly.
    return SystemNative_Stat(path, out);
}

static int set_times(const char *path, int fd, const TimeSpec *times)
{
    if (!times) return fail(EFAULT);
    OrbisKernelTimeval values[2];
    for (size_t i = 0; i < 2; ++i) {
        if ((uint64_t)times[i].tv_nsec >= 1000000000) return fail(EINVAL);
        values[i].tv_sec = times[i].tv_sec;
        values[i].tv_usec = times[i].tv_nsec / 1000;
    }
    return (int)io_result(path ? sceKernelUtimes(path, values) : sceKernelFutimes(fd, values));
}

int32_t SystemNative_UTimensat(const char *path, TimeSpec *times)
{
    char buffer[MaxPathBytes + 1];
    path = guest_path(path, buffer);
    return path ? set_times(path, -1, times) : -1;
}

int32_t SystemNative_FUTimens(intptr_t fd, TimeSpec *times)
{
    if (fd < 0 || fd > INT32_MAX) return fail(EBADF);
    if (orbis_memory_id(fd) || is_socket_id(fd)) return fail(ENOTSUP);
    return set_times(NULL, (int)fd, times);
}

int32_t SystemNative_ReadLink(const char *path, char *buffer, int32_t length)
{
    (void)buffer;
    (void)length;
    FileStatus status;
    if (SystemNative_LStat(path, &status))
        return -1;
    return fail((status.Mode & PAL_S_IFMT) == PAL_S_IFLNK ? ENOTSUP : EINVAL);
}

intptr_t SystemNative_Open(const char *path, int32_t flags, int32_t mode)
{
    char buffer[MaxPathBytes + 1];
    path = guest_path(path, buffer);
    if (!path)
        return -1;
    int access = flags & PAL_O_ACCESS_MODE_MASK;
    if (access > PAL_O_RDWR)
        return fail(EINVAL);
    // No fork/exec exists on this backend. libkernel accepts the Orbis flags
    // directly. Avoid the SDK open() wrapper's extra fcntl on CLOEXEC.
    const int supported = PAL_O_ACCESS_MODE_MASK | PAL_O_CLOEXEC | PAL_O_CREAT | PAL_O_EXCL |
                          PAL_O_TRUNC | PAL_O_SYNC | PAL_O_DIRECTORY;
    if (flags & ~supported)
        return fail(ENOTSUP);
    int native = access == PAL_O_RDONLY ? O_RDONLY : access == PAL_O_WRONLY ? O_WRONLY : O_RDWR;
    if (flags & PAL_O_CREAT) native |= O_CREAT;
    if (flags & PAL_O_EXCL) native |= O_EXCL;
    if (flags & PAL_O_TRUNC) native |= O_TRUNC;
    if (flags & PAL_O_SYNC) native |= O_SYNC;
    if (flags & PAL_O_DIRECTORY) native |= O_DIRECTORY;
    int fd = (int)io_result(sceKernelOpen(path, native, (OrbisKernelMode)mode));
    if (fd < 0) return -1;
    return orbis_track_open(fd, access);
}

int32_t SystemNative_Close(intptr_t fd)
{
    if (is_socket_id(fd)) return atomic_load(&orbis_socket_ops)->close(fd);
    return orbis_close_file(fd);
}

int32_t SystemNative_Read(intptr_t fd, void *buffer, int32_t size)
{
    if (size < 0) return fail(EINVAL);
    if (fd == STDIN_FILENO) return fail(ENOTSUP);
    return (int32_t)io_result((int64_t)sceKernelRead((int)fd, buffer, (size_t)size));
}

int32_t SystemNative_Write(intptr_t fd, const void *buffer, int32_t size)
{
    if (size < 0) return fail(EINVAL);
    return (int32_t)io_result((int64_t)sceKernelWrite((int)fd, buffer, (size_t)size));
}

int32_t SystemNative_PRead(intptr_t fd, void *buffer, int32_t size, int64_t offset)
{
    if (size < 0 || offset < 0) return fail(EINVAL);
    return (int32_t)io_result((int64_t)sceKernelPread((int)fd, buffer, (size_t)size, offset));
}

int32_t SystemNative_PWrite(intptr_t fd, void *buffer, int32_t size, int64_t offset)
{
    if (size < 0 || offset < 0) return fail(EINVAL);
    return (int32_t)io_result((int64_t)sceKernelPwrite((int)fd, buffer, (size_t)size, offset));
}

int64_t SystemNative_LSeek(intptr_t fd, int64_t offset, int32_t whence)
{
    _Static_assert(PAL_SEEK_SET == SEEK_SET && PAL_SEEK_CUR == SEEK_CUR &&
                   PAL_SEEK_END == SEEK_END, "seek ABI");
    if (whence < PAL_SEEK_SET || whence > PAL_SEEK_END)
        return fail(EINVAL);
    return io_result(sceKernelLseek((int)fd, offset, whence));
}

int32_t SystemNative_FTruncate(intptr_t fd, int64_t size)
{
    if (orbis_memory_id(fd)) return orbis_memory_resize((int)fd, size);
    return (int32_t)io_result(sceKernelFtruncate((int)fd, size));
}

int32_t SystemNative_FSync(intptr_t fd)
{
    return (int32_t)io_result(sceKernelFsync((int)fd));
}

int32_t SystemNative_FLock(intptr_t fd, int32_t operation)
{
    _Static_assert(PAL_LOCK_SH == LOCK_SH && PAL_LOCK_EX == LOCK_EX &&
                   PAL_LOCK_NB == LOCK_NB && PAL_LOCK_UN == LOCK_UN, "flock ABI");
    return flock((int)fd, operation);
}

uint32_t SystemNative_FileSystemSupportsLocking(intptr_t fd, int32_t operation, int32_t accessWrite)
{
    (void)accessWrite;
    if (operation != PAL_LOCK_EX && operation != PAL_LOCK_SH)
        return 0;
    FileStatus status;
    return fd >= 3 && !SystemNative_FStat(fd, &status) && (status.Mode & PAL_S_IFMT) == PAL_S_IFREG;
}

int32_t SystemNative_FAllocate(intptr_t fd, int64_t offset, int64_t length)
{
    (void)fd; (void)offset; (void)length;
    return fail(ENOTSUP);
}

int32_t SystemNative_PosixFAdvise(intptr_t fd, int64_t offset, int64_t length, int32_t advice)
{
    (void)fd; (void)offset; (void)length; (void)advice;
    return ENOTSUP; // posix_fadvise returns the error number directly
}

int32_t SystemNative_MkDir(const char *path, int32_t mode)
{
    char buffer[MaxPathBytes + 1];
    path = guest_path(path, buffer);
    return path ? (int32_t)io_result(sceKernelMkdir(path, (OrbisKernelMode)mode)) : -1;
}

// Path.GetTempFileName and Directory.CreateTempSubdirectory use six ASCII
// placeholders in a caller-owned UTF-8 buffer. Names are not secrets.
// Enforce uniqueness with exclusive creation, never a check followed by open.
static intptr_t create_temporary(char *path, int32_t suffix, bool directory)
{
    if (!path) return fail(EFAULT);
    size_t length = strnlen(path, MaxPathBytes + 1);
    if (length > MaxPathBytes) return fail(ENAMETOOLONG);
    if (suffix < 0 || length < (size_t)suffix + 6) return fail(EINVAL);
    char *pattern = path + length - suffix - 6;
    if (memcmp(pattern, "XXXXXX", 6)) return fail(EINVAL);
    static const char alphabet[] = "abcdefghijklmnopqrstuvwxyz234567";
    for (int attempt = 0; attempt < 128; ++attempt) {
        uint8_t bytes[6];
        SystemNative_GetNonCryptographicallySecureRandomBytes(bytes, 6);
        for (size_t i = 0; i < 6; ++i) pattern[i] = alphabet[bytes[i] & 31];
        intptr_t result = directory ? SystemNative_MkDir(path, 0700) :
            SystemNative_Open(path, PAL_O_RDWR | PAL_O_CREAT | PAL_O_EXCL, 0600);
        if (result >= 0 || errno != EEXIST) return result;
    }
    return fail(EEXIST);
}

char *SystemNative_MkdTemp(char *path)
{
    return create_temporary(path, 0, true) < 0 ? NULL : path;
}

intptr_t SystemNative_MksTemps(char *path, int32_t suffix)
{
    return create_temporary(path, suffix, false);
}

int32_t SystemNative_RmDir(const char *path)
{
    char buffer[MaxPathBytes + 1];
    path = guest_path(path, buffer);
    return path ? (int32_t)io_result(sceKernelRmdir(path)) : -1;
}

int32_t SystemNative_Unlink(const char *path)
{
    char buffer[MaxPathBytes + 1];
    path = guest_path(path, buffer);
    if (!path) return -1;
    // v.0.21.0 shadPS4 on Windows can acknowledge unlink while leaving the
    // same file visible. Check identity so a concurrent replacement file
    // does not turn a successful unlink into an error.
    FileStatus before, after;
    if (read_status(path, -1, &before)) return -1;
    if (io_result(sceKernelUnlink(path)) < 0) return -1;
    if (read_status(path, -1, &after))
        return errno == ENOENT ? 0 : -1;
    if (before.Dev == after.Dev && before.Ino == after.Ino)
        return fail(EIO);
    return 0;
}

int32_t SystemNative_Rename(const char *oldPath, const char *newPath)
{
    char oldBuffer[MaxPathBytes + 1], newBuffer[MaxPathBytes + 1];
    oldPath = guest_path(oldPath, oldBuffer);
    if (!oldPath)
        return -1;
    newPath = guest_path(newPath, newBuffer);
    return newPath ? (int32_t)io_result(sceKernelRename(oldPath, newPath)) : -1;
}

int32_t SystemNative_Access(const char *path, int32_t mode)
{
    if (mode == PAL_F_OK) {
        FileStatus status;
        return SystemNative_Stat(path, &status);
    }
    if (mode != PAL_R_OK)
        return fail(ENOTSUP);
    intptr_t fd = SystemNative_Open(path, PAL_O_RDONLY, 0);
    return fd == -1 ? -1 : SystemNative_Close(fd);
}

// libkernel getdents returns variable-length records in a single byte buffer.
typedef struct {
    int fd, at, count;
    _Alignas(struct dirent) unsigned char buffer[4096];
} DirectoryReader;

DIR *SystemNative_OpenDir(const char *path)
{
    DirectoryReader *reader = calloc(1, sizeof(*reader));
    if (!reader)
        return NULL;
    reader->fd = (int)SystemNative_Open(path, PAL_O_RDONLY | PAL_O_DIRECTORY, 0);
    if (reader->fd < 0) {
        int error = errno;
        free(reader);
        errno = error;
        return NULL;
    }
    return (DIR *)reader;
}

int32_t SystemNative_ReadDir(DIR *dir, DirectoryEntry *out)
{
    DirectoryReader *reader = (DirectoryReader *)dir;
    *out = (DirectoryEntry){0};
    if (reader->at == reader->count) {
        int n = (int)io_result(sceKernelGetdents(reader->fd, (char *)reader->buffer,
                                                sizeof(reader->buffer)));
        if (n < 0) return errno;
        if (n == 0) return -1;
        if ((size_t)n > sizeof(reader->buffer)) return EIO;
        reader->count = n;
        reader->at = 0;
    }
    size_t left = (size_t)(reader->count - reader->at);
    size_t header = offsetof(struct dirent, d_name);
    if (left < header || reader->at % _Alignof(struct dirent)) return EIO;
    const struct dirent *entry = (const struct dirent *)(reader->buffer + reader->at);
    if (entry->d_reclen > left || entry->d_reclen < header + entry->d_namlen + 1 ||
        entry->d_name[entry->d_namlen] != '\0')
        return EIO;
    _Static_assert(PAL_DT_REG == DT_REG && PAL_DT_DIR == DT_DIR && PAL_DT_LNK == DT_LNK, "dirent ABI");
    out->Name = entry->d_name;
    out->NameLength = entry->d_namlen;
    out->InodeType = entry->d_type;
    reader->at += entry->d_reclen;
    return 0;
}

int32_t SystemNative_CloseDir(DIR *dir)
{
    DirectoryReader *reader = (DirectoryReader *)dir;
    int fd = reader->fd;
    free(reader);
    return SystemNative_Close(fd);
}

int32_t SystemNative_CanGetHiddenFlag(void) { return false; }
int32_t SystemNative_LChflagsCanSetHiddenFlag(void) { return false; }

int32_t SystemNative_FcntlGetIsNonBlocking(intptr_t fd, int32_t *nonBlocking)
{
    if (is_socket_id(fd)) return atomic_load(&orbis_socket_ops)->blocking(fd, nonBlocking, 0);
    // Only blocking opens are permitted above. No fcntl HLE is required.
    if (fd < 0) return fail(EBADF);
    if (fd > STDERR_FILENO) {
        FileStatus status;
        if (SystemNative_FStat(fd, &status)) return -1;
        if ((status.Mode & PAL_S_IFMT) != PAL_S_IFREG) return fail(ENOTSUP);
    }
    *nonBlocking = 0;
    return 0;
}

int32_t SystemNative_ReadFromNonblocking(intptr_t fd, void *buffer, int32_t size)
{
    int32_t blocking;
    if (SystemNative_FcntlGetIsNonBlocking(fd, &blocking)) return -1;
    return SystemNative_Read(fd, buffer, size);
}

int32_t SystemNative_WriteToNonblocking(intptr_t fd, const void *buffer, int32_t size)
{
    int32_t blocking;
    if (SystemNative_FcntlGetIsNonBlocking(fd, &blocking)) return -1;
    return SystemNative_Write(fd, buffer, size);
}

int32_t SystemNative_Poll(PollEvent *events, uint32_t count, int32_t milliseconds, uint32_t *triggered)
{
    if (!triggered || (!events && count)) return Error_EFAULT;
    int sockets = 0;
    *triggered = 0;
    // Regular files and redirected output are synchronous. Other devices are
    // not exposed here: the emulator does not currently implement POSIX poll.
    for (uint32_t i = 0; i < count; ++i) {
        PollEvent *event = events + i;
        event->TriggeredEvents = 0;
        if (event->FileDescriptor < 0) continue;
        if (is_socket_id(event->FileDescriptor)) { sockets = 1; continue; }
        if (event->FileDescriptor == STDIN_FILENO) return Error_ENOTSUP;
        if (event->FileDescriptor <= STDERR_FILENO) {
            event->TriggeredEvents = event->Events & PAL_POLLOUT;
        } else {
            FileStatus status;
            if (SystemNative_FStat(event->FileDescriptor, &status))
                event->TriggeredEvents = PAL_POLLNVAL;
            else if ((status.Mode & PAL_S_IFMT) == PAL_S_IFREG)
                event->TriggeredEvents = event->Events & (PAL_POLLIN | PAL_POLLOUT);
            else
                return Error_ENOTSUP;
        }
        if (event->TriggeredEvents) ++*triggered;
    }
    if (sockets)
        return atomic_load(&orbis_socket_ops)->poll(events, count, *triggered ? 0 : milliseconds, triggered);
    if (!*triggered && milliseconds != 0) return Error_ENOTSUP;
    return Error_SUCCESS;
}

// Console.Out and Console.Error use redirected UTF-8 streams. There is no
// line editor, interactive terminal, SIGWINCH or console control handler.
int32_t SystemNative_IsATty(intptr_t fd)
{
    errno = fd < 0 ? EBADF : ENOTTY;
    return 0;
}

void SystemNative_UninitializeTerminal(void)
{
    fflush(stdout);
    fflush(stderr);
}

int32_t SystemNative_InitializeTerminalAndSignalHandling(void)
{
    // In redirected mode the only terminal state we own is output buffering.
    // Verify both guest outputs and arrange to flush them on normal exit.
    if (SystemNative_Write(STDOUT_FILENO, "", 0) != 0 ||
        SystemNative_Write(STDERR_FILENO, "", 0) != 0)
        return 0;
    if (atexit(SystemNative_UninitializeTerminal)) {
        errno = ENOMEM;
        return 0;
    }
    return 1;
}

int32_t SystemNative_GetWindowSize(intptr_t fd, WinSize *size)
{
    *size = (WinSize){0};
    return fail(fd < 0 ? EBADF : ENOTTY);
}

int32_t SystemNative_ReadStdin(void *buffer, int32_t length)
{
    return SystemNative_Read(STDIN_FILENO, buffer, length);
}

static void interactive_only(const char *name)
{
    fprintf(stderr, "OpenOrbis: %s requires an interactive terminal\n", name);
    fflush(stderr);
    errno = ENOTTY;
}

void SystemNative_SetKeypadXmit(intptr_t fd, const char *text)
{
    (void)fd; (void)text;
    interactive_only(__func__);
}

void SystemNative_SetTerminalInvalidationHandler(TerminalInvalidationCallback callback)
{
    (void)callback;
    interactive_only(__func__);
}

void SystemNative_GetControlCharacters(int32_t *names, uint8_t *values, int32_t count,
                                        uint8_t *disabled)
{
    (void)names;
    *disabled = 0;
    if (count > 0) memset(values, *disabled, (size_t)count);
    interactive_only(__func__);
}

void SystemNative_InitializeConsoleBeforeRead(uint8_t minimum, uint8_t timeout)
{
    (void)minimum; (void)timeout;
    interactive_only(__func__);
}

void SystemNative_UninitializeConsoleAfterRead(void)
{
    interactive_only(__func__);
}

int64_t SystemNative_SysConf(int32_t name)
{
    return name == PAL_SC_PAGESIZE ? 16384 : fail(ENOTSUP);
}

int32_t SystemNative_GetPid(void) { return getpid(); }

char *SystemNative_GetCwd(char *buffer, int32_t size)
{
    if (size < (int32_t)sizeof(APP_ROOT)) {
        errno = ERANGE;
        return NULL;
    }
    return memcpy(buffer, APP_ROOT, sizeof(APP_ROOT));
}

int32_t SystemNative_ChDir(const char *path)
{
    (void)path;
    return fail(ENOTSUP); // The guest's application root is fixed.
}

char *SystemNative_GetProcessPath(void)
{
    const char *path = APP_ROOT "/eboot.bin";
    FileStatus status;
    if (SystemNative_Stat(path, &status)) return NULL;
    return strdup(path);
}

uint32_t SystemNative_GetEUid(void)
{
    // No setuid, fork or exec on this backend. UID is the process identity.
    return getuid();
}

uint32_t SystemNative_GetEGid(void)
{
    errno = ENOTSUP;
    return UINT32_MAX;
}

int32_t SystemNative_GetGroups(int32_t capacity, uint32_t *groups)
{
    (void)capacity; (void)groups;
    return fail(ENOTSUP);
}

int32_t SystemNative_GetPwUidR(uint32_t uid, Passwd *pwd, char *buffer, int32_t length)
{
    (void)uid; (void)buffer; (void)length;
    *pwd = (Passwd){0};
    errno = ENOTSUP;
    return ENOTSUP;
}

// The SDK's sceKernelWritev prototype omits the vector count.
extern int64_t orbis_writev(int fd, const OrbisKernelIovec *vectors, int count)
    __asm__("sceKernelWritev");

_Static_assert(sizeof(IOVector) == sizeof(OrbisKernelIovec) &&
               offsetof(IOVector, Count) == offsetof(OrbisKernelIovec, len), "iovec ABI");

int64_t SystemNative_PReadV(intptr_t fd, IOVector *vectors, int32_t count, int64_t offset)
{
    if (count < 0 || offset < 0) return fail(EINVAL);
    if (!count) return 0;
    return io_result((int64_t)sceKernelPreadv((int)fd, (const OrbisKernelIovec *)vectors, count, offset));
}

int64_t SystemNative_PWriteV(intptr_t fd, IOVector *vectors, int32_t count, int64_t offset)
{
    if (count < 0 || offset < 0) return fail(EINVAL);
    if (!count) return 0;
    return io_result((int64_t)sceKernelPwritev((int)fd, (const OrbisKernelIovec *)vectors, count, offset));
}

int64_t SystemNative_ReadV(intptr_t fd, IOVector *vectors, int32_t count)
{
    if (count < 0) return fail(EINVAL);
    if (!count) return 0;
    if (fd == STDIN_FILENO) return fail(ENOTSUP);
    return io_result((int64_t)sceKernelReadv((int)fd, (const OrbisKernelIovec *)vectors, count));
}

int64_t SystemNative_WriteV(intptr_t fd, IOVector *vectors, int32_t count)
{
    if (count < 0) return fail(EINVAL);
    if (!count) return 0;
    return io_result(orbis_writev((int)fd, (const OrbisKernelIovec *)vectors, count));
}

int32_t SystemNative_CopyFile(intptr_t source, intptr_t destination, int64_t length)
{
    if (source == destination || length < 0) return fail(EINVAL);
    uint8_t buffer[8192];
    for (;;) {
        int n = SystemNative_Read(source, buffer, sizeof(buffer));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return n;
        for (int at = 0; at < n; ) {
            int written = SystemNative_Write(destination, buffer + at, n - at);
            if (written < 0 && errno == EINTR) continue;
            if (written < 0) return -1;
            if (written == 0) return fail(EIO);
            at += written;
        }
    }
}

int32_t SystemNative_Link(const char *source, const char *destination)
{
    // Unix File.Move has a copy fallback for filesystems without hard links.
    (void)source; (void)destination;
    return fail(ENOTSUP);
}

int32_t SystemNative_GetHostName(uint8_t *name, int32_t length)
{
    if (name && length > 0) name[0] = 0;
    return fail(ENOTSUP);
}

