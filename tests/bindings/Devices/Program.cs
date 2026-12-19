using System;
using OpenOrbis;
using EmuKeyboard = OpenOrbis.ShadPS4.Keyboard;
using EmuSave = OpenOrbis.ShadPS4.SaveData;
using Mouse = OpenOrbis.ShadPS4.Mouse;

// Dedicated shadPS4 test using a clean runner profile with keyboard and mouse input off.
internal static unsafe class Program
{
    private static int Check(int result, string operation)
    {
        if (result < 0) throw new InvalidOperationException($"{operation} failed (0x{result:x8})");
        return result;
    }

    private static void Input(int user)
    {
        Check(Keyboard.sceKeyboardInit(), "keyboard init");
        int keyboard = Check(Keyboard.sceKeyboardOpen(user, 0, 0, null), "keyboard open");
        try
        {
            if (EmuKeyboard.ReadState(-1, out _) >= 0) throw new Exception("invalid keyboard handle accepted");
            Check(EmuKeyboard.ReadState(keyboard, out var keys), "keyboard read");
            if (keys.nkeys != 0) throw new Exception("expected keyboard disabled");
        }
        finally { Check(Keyboard.sceKeyboardClose(keyboard), "keyboard close"); }
        Console.WriteLine("DEVICE keyboard disabled=1 invalid-handle=rejected");

        Check(Mouse.sceMouseInit(), "mouse init");
        int mouse = Check(Mouse.sceMouseOpen(user, 0, 0, null), "mouse open");
        try
        {
            Mouse.OrbisMouseData data = new() { connected = 1 };
            if (Mouse.sceMouseRead(mouse, &data, 0) >= 0) throw new Exception("accepted invalid mouse count");
            if (Mouse.sceMouseRead(mouse, &data, 1) != 1 || data.connected != 0)
                throw new Exception("expected mouse disconnected");
        }
        finally { Check(Mouse.sceMouseClose(mouse), "mouse close"); }
        Console.WriteLine("DEVICE mouse disconnected=1 invalid-count=rejected");
    }

    private static void Save(int user)
    {
        Check(EmuSave.sceSaveDataInitialize3(null), "save init");
        try
        {
            SaveData.OrbisSaveDataDirName name = default;
            "bindings"u8.CopyTo(new Span<byte>(name.data, 32));
            // OpenOrbis _types/save_data.h defines 96 blocks minimum and RDWR | CREATE.
            EmuSave.OrbisSaveDataMount2 request = new() { userId = user, dirName = &name, blocks = 96, mountMode = 2 | 4 };
            EmuSave.OrbisSaveDataMountResult mounted = default;
            if (EmuSave.sceSaveDataMount2(null, &mounted) >= 0) throw new Exception("null save request accepted");
            Check(EmuSave.sceSaveDataMount2(&request, &mounted), "mount");
            EmuSave.OrbisSaveDataMountInfo info = default;
            try
            {
                Check(EmuSave.sceSaveDataGetMountInfo(&mounted.mountPoint, &info), "mount info");
                if (info.blocks != request.blocks || info.freeBlocks > info.blocks)
                    throw new Exception("unexpected mount capacity");
            }
            finally { Check(SaveData.sceSaveDataUmount(&mounted.mountPoint), "unmount"); }
            if (EmuSave.sceSaveDataUmountWithBackup(&mounted.mountPoint) >= 0)
                throw new Exception("unmounted path accepted");
            Console.WriteLine($"DEVICE save blocks={info.blocks} invalid-request=rejected unmounted=rejected");
        }
        finally { Check(EmuSave.sceSaveDataTerminate(), "save terminate"); }
    }

    private static int Main()
    {
        try
        {
            Check(UserService.sceUserServiceInitialize(null), "user init");
            try
            {
                int user;
                Check(UserService.sceUserServiceGetInitialUser(&user), "user id");
                Input(user);
                Save(user);
            }
            finally { Check(UserService.sceUserServiceTerminate(), "user terminate"); }
            Console.WriteLine("DEVICES C# PASS exit=0");
            return 0;
        }
        catch (Exception error)
        {
            Console.WriteLine($"DEVICES FAIL {error.Message}");
            return 1;
        }
    }
}
