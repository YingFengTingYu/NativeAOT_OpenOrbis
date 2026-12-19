// Standalone HLE control. Does not link System.Native or any .NET libraries.
#include <orbis/libkernel.h>
#include <fcntl.h>
#include <stdio.h>

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *path = "/temp/openorbis-unlink.bin";
    int fd = sceKernelOpen(path, O_RDWR | O_CREAT | O_EXCL, 0600);
    if (fd < 0) return 31;
    if (sceKernelWrite(fd, "x", 1) != 1 || sceKernelClose(fd)) return 32;
    OrbisKernelStat st;
    if (sceKernelStat(path, &st)) return 33;
    int rc = sceKernelUnlink(path);
    int after = sceKernelStat(path, &st);
    printf("UNLINK sceKernelUnlink=%08x post-stat=%08x\n", (unsigned)rc, (unsigned)after);
    if (rc) return 34;
    if (after == 0) {
        puts("UNLINK FAIL file still exists exit=40");
        return 40;
    }
    if ((unsigned)after != ORBIS_KERNEL_ERROR_ENOENT) return 35;
    puts("UNLINK PASS exit=0");
    return 0;
}
