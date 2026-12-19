// Probe the public SDK directly. No PAL symbols are linked into this image.
#include <orbis/libkernel.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/statvfs.h>
#include <unistd.h>

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    int fd = sceKernelOpen("/temp/control.bin", O_RDWR | O_CREAT | O_EXCL, 0600);
    if (fd < 0) return 10;
    struct flock range = { .l_type = F_WRLCK, .l_whence = SEEK_SET, .l_start = 8, .l_len = 16 };
    int rc = sceKernelFcntl(fd, F_SETLK, &range);
    printf("RAW sceKernelFcntl(F_SETLK) rc=%08x\n", (unsigned)rc);
    if (rc) return 12;
    // A real implementation would fail on this invalid descriptor.
    rc = sceKernelFcntl(-1, F_SETLK, &range);
    printf("RAW sceKernelFcntl(invalid fd) rc=%08x\n", (unsigned)rc);
    if (rc) return 13;
    errno = 0;
    rc = fcntl(fd, F_SETLK, &range);
    printf("RAW fcntl(F_SETLK) rc=%08x errno=%d\n", (unsigned)rc, errno);
    if (rc) return 14;
    struct statvfs space = {0};
    errno = 0;
    rc = fstatvfs(fd, &space);
    printf("RAW fstatvfs rc=%08x errno=%d blocks=%llu unit=%lu\n",
           (unsigned)rc, errno, (unsigned long long)space.f_blocks, (unsigned long)space.f_frsize);
    if (rc || space.f_blocks || space.f_frsize) return 15;
    int ends[2] = {-1, -1};
    errno = 0;
    rc = pipe(ends);
    printf("RAW pipe rc=%08x errno=%d reader=%d writer=%d\n", (unsigned)rc, errno, ends[0], ends[1]);
    if (rc || ends[0] != -1 || ends[1] != -1) return 16;
    if (sceKernelClose(fd)) return 11;
    puts("RAW unimplemented calls returned success exit=41");
    return 41;
}
