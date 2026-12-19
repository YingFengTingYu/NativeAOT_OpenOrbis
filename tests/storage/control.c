// SDK-only guest control. No .NET PAL is linked into this image.
#include <orbis/libkernel.h>
#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { printf("STORAGE C fail line %d: %s\n", __LINE__, #expr); return __LINE__; } } while (0)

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
    puts("STORAGE C PASS exit=0");
    return 0;
}
