// SDK-only guest control. No .NET PAL is linked into this image.
#include <orbis/libkernel.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#define CHECK(expr) do { if (!(expr)) { printf("STORAGE C fail line %d: %s\n", __LINE__, #expr); return __LINE__; } } while (0)

enum { page = 16384, size = page * 3 };

static int test_memory(void)
{
    off_t physical = -1;
    CHECK(!sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), size, page,
                                         ORBIS_KERNEL_WB_ONION, &physical));
    void *first = NULL, *second = NULL;
    CHECK(!sceKernelMapDirectMemory(&first, size, ORBIS_KERNEL_PROT_CPU_RW, 0, physical, page));
    memset(first, 0, size);
    CHECK(!sceKernelMapDirectMemory(&second, size, ORBIS_KERNEL_PROT_CPU_READ, 0, physical, page));
    uint8_t *rw = first;
    const volatile uint8_t *ro = second;
    CHECK(first != second && !ro[page+19]);
    rw[page+19] = 42;
    CHECK(ro[page+19] == 42 && !sceKernelMunmap(first, size));
    CHECK(ro[page+19] == 42 && !sceKernelMunmap(second, size));
    CHECK(!sceKernelReleaseDirectMemory(physical, size));
    puts("STORAGE C direct memory aliases and view lifetime PASS");
    return 0;
}

static int test_file(void)
{
    const char *path = "/temp/storage.bin";
    int fd = sceKernelOpen(path, O_CREAT | O_RDWR | O_TRUNC, 0600);
    static uint8_t source[size];
    for (int i = 0; i < size; ++i) source[i] = (uint8_t)(i * 31 + i / 97);
    CHECK(fd > 2 && sceKernelWrite(fd, source, size) == size);
    CHECK(!sceKernelFsync(fd) && !sceKernelClose(fd));
    fd = sceKernelOpen(path, O_RDONLY, 0);
    void *first = NULL, *second = NULL;
    CHECK(fd > 2 && !sceKernelMmap(NULL, page, PROT_READ, MAP_SHARED, fd, page, &first));
    CHECK(!memcmp(first, source + page, page));
    printf("STORAGE C read-only map at 16384, kernel cursor %ld\n", (long)sceKernelLseek(fd, 0, SEEK_CUR));
    CHECK(!sceKernelMunmap(first, page) && !sceKernelClose(fd));
    fd = sceKernelOpen(path, O_RDWR, 0);
    int prot = PROT_READ | PROT_WRITE;
    first = NULL;
    CHECK(fd > 2 && !sceKernelMmap(NULL, size, prot, MAP_SHARED, fd, 0, &first));
    CHECK(!sceKernelMmap(NULL, page, prot, MAP_SHARED, fd, page, &second));
    CHECK(!sceKernelMprotect(second, page, PROT_READ));
    uint8_t *rw = first, byte = 0;
    const volatile uint8_t *ro = second;
    rw[page+19] = 42;
    CHECK(ro[19] == 42 && !sceKernelFsync(fd));
    CHECK(sceKernelPread(fd, &byte, 1, page+19) == 1 && byte == 42);
    CHECK(!sceKernelMunmap(first, size) && !sceKernelMunmap(second, page));
    CHECK(!sceKernelClose(fd));
    puts("STORAGE C shared file aliases and readback PASS");
    return 0;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    int result = 0;
    int id = (int)sceKernelLoadStartModule("/app0/plugins/storage.prx", 0, NULL, 0, NULL, &result);
    CHECK(id >= 0 && result == 0);
    void *missing = NULL;
    CHECK(sceKernelDlsym(id, "does_not_exist", &missing) != 0 && !missing);
    int (*add)(int, int) = NULL;
    CHECK(!sceKernelDlsym(id, "storage_add", (void **)&add) && add && add(17, 25) == 42);
    CHECK(!sceKernelStopUnloadModule(id, 0, NULL, 0, NULL, &result) && result == 0);
    puts("STORAGE C PRX storage_add = 42, missing symbol rejected, stop requested");
    int error = test_file();
    if (!error) error = test_memory();
    if (error) return error;
    puts("STORAGE C PASS exit=0");
    return 0;
}
