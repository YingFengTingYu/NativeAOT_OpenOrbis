// Standalone HLE control. Does not link System.Native or any .NET libraries.
#include <orbis/libkernel.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

static int check_delete(const char *path, const char *operation, int (*erase)(const char *), int keep_open)
{
    int fd = sceKernelOpen(path, O_RDWR | O_CREAT | O_EXCL, 0600);
    if (fd < 0) return 31;
    if (sceKernelWrite(fd, "x", 1) != 1 || sceKernelFsync(fd)) return 32;
    if (!keep_open && sceKernelClose(fd)) return 32;
    OrbisKernelStat st;
    if (sceKernelStat(path, &st)) return 33;
    int rc = erase(path);
    int immediate = sceKernelStat(path, &st);
    if (keep_open && sceKernelClose(fd)) return 32;
    int after = sceKernelStat(path, &st);
    printf("UNLINK %s open=%d rc=%08x immediate=%08x after-close=%08x\n",
           operation, keep_open, (unsigned)rc, (unsigned)immediate, (unsigned)after);
    if (rc) return 34;
    if (after == 0 && immediate == 0) return 40;
    if ((unsigned)after != ORBIS_KERNEL_ERROR_ENOENT ||
        (unsigned)immediate != ORBIS_KERNEL_ERROR_ENOENT) return 35;
    return 0;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    int checks[] = {
        check_delete("/temp/unlink-kernel", "sceKernelUnlink", sceKernelUnlink, 0),
        check_delete("/temp/unlink-open", "sceKernelUnlink", sceKernelUnlink, 1),
        check_delete("/temp/unlink-posix", "unlink", unlink, 0),
        check_delete("/temp/unlink-stdio", "remove", remove, 0)
    };
    size_t failed = 0;
    for (size_t i = 0; i < sizeof(checks) / sizeof(checks[0]); ++i) {
        if (!checks[i]) continue;
        if (checks[i] != 40) return checks[i];
        ++failed;
    }
    if (failed == sizeof(checks) / sizeof(checks[0])) {
        puts("UNLINK FAIL all four calls retained the file exit=40");
        return 40;
    }
    if (failed) return 41;
    puts("UNLINK PASS exit=0");
    return 0;
}
