// File and redirected-console test on the guest's /app0 and /temp mounts.
#include <orbis/libkernel.h>
#include "pal_io.h"
#include "pal_console.h"
#include "pal_process.h"

#define CHECK(expr) do { if (!(expr)) { printf("SYSTEM io fail line=%d errno=%d: %s\n", __LINE__, errno, #expr); return __LINE__; } } while (0)

int check_io(void)
{
    CHECK(SystemNative_InitializeTerminalAndSignalHandling());
    CHECK(!SystemNative_IsATty(1) && errno == ENOTTY);
    char message[] = "SYSTEM redirected stdout ok\n";
    CHECK(SystemNative_Write(1, message, sizeof(message)-1) == sizeof(message)-1);
    CHECK(SystemNative_ReadStdin(message, 1) == -1 && errno == ENOTSUP);
    char cwd[64];
    CHECK(SystemNative_GetCwd(cwd, sizeof(cwd)) && strcmp(cwd, "/app0") == 0);
    CHECK(SystemNative_GetPid() > 0);
    char *path = SystemNative_GetProcessPath();
    CHECK(path && !strcmp(path, "/app0/eboot.bin"));
    free(path);
    CHECK(SystemNative_SysConf(PAL_SC_PAGESIZE) == 16384);

    FileStatus s;
    CHECK(!SystemNative_Stat("content/item.bin", &s) && s.Size == 4);
    CHECK(s.HardLinkCount == 1 && (s.Mode & PAL_S_IFMT) == PAL_S_IFREG);
    CHECK(!SystemNative_LStat("/app0/content", &s) && (s.Mode & PAL_S_IFMT) == PAL_S_IFDIR);
    CHECK(SystemNative_Stat("missing.bin", &s) == -1 && errno == ENOENT);
    CHECK(SystemNative_ConvertErrorPlatformToPal(errno) == Error_ENOENT);
    CHECK(SystemNative_ConvertErrorPalToPlatform(Error_EACCES) == EACCES);
    CHECK(SystemNative_Open("/app0/content/item.bin", PAL_O_WRONLY, 0) == -1 && errno == EROFS);
    intptr_t fd = SystemNative_Open("content/item.bin", PAL_O_CLOEXEC | PAL_O_RDONLY, 0);
    CHECK(fd > 2);
    CHECK(!SystemNative_FStat(fd, &s) && s.Size == 4 && s.HardLinkCount == 1);
    CHECK(SystemNative_FileSystemSupportsLocking(fd, PAL_LOCK_SH, 0));
    CHECK(!SystemNative_FLock(fd, PAL_LOCK_SH | PAL_LOCK_NB));
    uint8_t data[8] = {0};
    CHECK(SystemNative_PRead(fd, data, 2, 1) == 2 && data[0] == 2 && data[1] == 3);
    CHECK(SystemNative_LSeek(fd, 0, PAL_SEEK_CUR) == 0);
    CHECK(SystemNative_Read(fd, data, sizeof(data)) == 4 && data[0] == 1 && data[3] == 4);
    uint8_t left[2], right[2];
    IOVector vectors[2] = {{left,2}, {right,2}};
    CHECK(SystemNative_PReadV(fd, vectors, 2, 0) == 4 && left[1] == 2 && right[0] == 3);
    CHECK(SystemNative_LSeek(fd, 0, PAL_SEEK_SET) == 0);
    CHECK(SystemNative_ReadV(fd, vectors, 2) == 4 && right[1] == 4);
    CHECK(!SystemNative_FLock(fd, PAL_LOCK_UN));
    CHECK(!SystemNative_Close(fd));
    puts("SYSTEM app0 stat open flock seek read errno ok");

    DIR *dir = SystemNative_OpenDir("/app0/content");
    CHECK(dir);
    DirectoryEntry ent;
    int found = 0, rc;
    while ((rc = SystemNative_ReadDir(dir, &ent)) == 0) {
        if (!strcmp(ent.Name, "item.bin") && ent.NameLength == 8 && ent.InodeType == PAL_DT_REG)
            found++;
    }
    CHECK(rc == -1 && found == 1);
    CHECK(!SystemNative_CloseDir(dir));
    puts("SYSTEM app0 directory enumeration ok");

    CHECK(!SystemNative_MkDir("/temp/pal-test", 0777));
    fd = SystemNative_Open("/temp/pal-test/write.bin", PAL_O_RDWR | PAL_O_CREAT | PAL_O_EXCL, 0666);
    CHECK(fd > 2);
    CHECK(SystemNative_PWrite(fd, data, 4, 0) == 4);
    CHECK(SystemNative_PWriteV(fd, vectors, 2, 0) == 4);
    CHECK(SystemNative_LSeek(fd, 0, PAL_SEEK_SET) == 0);
    CHECK(SystemNative_WriteV(fd, vectors, 2) == 4);
    CHECK(SystemNative_LSeek(fd, 0, PAL_SEEK_SET) == 0);
    intptr_t source = SystemNative_Open("content/item.bin", PAL_O_RDONLY, 0);
    CHECK(source > 2 && !SystemNative_CopyFile(source, fd, 4) && !SystemNative_Close(source));
    CHECK(!SystemNative_FSync(fd));
    CHECK(!SystemNative_FTruncate(fd, 2));
    CHECK(!SystemNative_FStat(fd, &s) && s.Size == 2);
    memset(data, 0, sizeof(data));
    CHECK(SystemNative_PRead(fd, data, 4, 0) == 2 && data[0] == 1 && data[1] == 2);
    CHECK(!SystemNative_Close(fd));
    CHECK(!SystemNative_Rename("/temp/pal-test/write.bin", "/temp/pal-test/renamed.bin"));
    puts("SYSTEM temp create vectors copy fsync truncate rename ok");
    if (SystemNative_Unlink("/temp/pal-test/renamed.bin")) {
        CHECK(errno == EIO);
        CHECK(!SystemNative_Stat("/temp/pal-test/renamed.bin", &s) && s.Size == 2);
        puts("SYSTEM unlink unsupported: kernel retained file, PAL returned EIO");
        return 0;
    }
    CHECK(SystemNative_Stat("/temp/pal-test/renamed.bin", &s) == -1 && errno == ENOENT);
    CHECK(!SystemNative_RmDir("/temp/pal-test"));
    puts("SYSTEM temp unlink rmdir ok");
    return 0;
}
