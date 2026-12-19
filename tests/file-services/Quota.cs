using OpenOrbis;
using EmuSave = OpenOrbis.ShadPS4.SaveData;

internal static unsafe class Program
{
    private const int Block = 32768;
    private static void Check(int rc, string call)
    {
        if (rc < 0) throw new IOException($"{call} failed with 0x{rc:x8}");
    }

    private static long Verify(DriveInfo drive, SaveData.OrbisSaveDataMountPoint* point)
    {
        EmuSave.OrbisSaveDataMountInfo info = default;
        Check(EmuSave.sceSaveDataGetMountInfo(point, &info), "query");
        if (info.blocks != 96 || info.freeBlocks > info.blocks || drive.TotalSize != (long)info.blocks * Block ||
            drive.TotalFreeSpace != (long)info.freeBlocks * Block || drive.AvailableFreeSpace != drive.TotalFreeSpace)
            throw new Exception("DriveInfo does not match the mounted quota");
        return drive.AvailableFreeSpace;
    }

    private static void TestQuota(int user)
    {
        SaveData.OrbisSaveDataDirName name = default;
        "quota"u8.CopyTo(new Span<byte>(name.data, 32));
        EmuSave.OrbisSaveDataMount2 request = new() { userId = user, dirName = &name, blocks = 96, mountMode = 2 | 4 };
        EmuSave.OrbisSaveDataMountResult mounted = default;
        Check(EmuSave.sceSaveDataMount2(&request, &mounted), "mount");
        string path = System.Runtime.InteropServices.Marshal.PtrToStringUTF8((nint)mounted.mountPoint.data)!;
        var drive = new DriveInfo(path);
        try
        {
            if (!drive.IsReady || !Array.Exists(DriveInfo.GetDrives(), d => d.Name == path))
                throw new Exception("Mount missing from DriveInfo");
            long before = Verify(drive, &mounted.mountPoint);
            File.WriteAllBytes(Path.Combine(path, "bytes.bin"), new byte[Block]);
            long after = Verify(drive, &mounted.mountPoint);
            if (before - after != Block || new DriveInfo(path + "/").AvailableFreeSpace != after)
                throw new Exception("Free space did not follow the write");
            Console.WriteLine($"QUOTA C# {path} total={drive.TotalSize} freeBefore={before} freeAfter={after}");
        }
        finally { Check(SaveData.sceSaveDataUmount(&mounted.mountPoint), "unmount"); }
        if (drive.IsReady || Array.Exists(DriveInfo.GetDrives(), d => d.Name == path))
            throw new Exception("Stale mount still reported");
        try { _ = drive.TotalSize; throw new Exception("Unmounted quota still accessible"); }
        catch (DriveNotFoundException) { }
        Console.WriteLine("QUOTA C# unmounted drive rejected");
    }

    private static int Main()
    {
        try
        {
            Check(UserService.sceUserServiceInitialize(null), "user service");
            try
            {
                int user;
                Check(UserService.sceUserServiceGetInitialUser(&user), "initial user");
                Check(EmuSave.sceSaveDataInitialize3(null), "save init");
                try { TestQuota(user); }
                finally { Check(EmuSave.sceSaveDataTerminate(), "save terminate"); }
            }
            finally { Check(UserService.sceUserServiceTerminate(), "user terminate"); }
            Console.WriteLine("QUOTA C# PASS exit=0");
            return 0;
        }
        catch (Exception e)
        {
            Console.Error.WriteLine($"QUOTA C# FAILED {e}");
            return 1;
        }
    }
}
