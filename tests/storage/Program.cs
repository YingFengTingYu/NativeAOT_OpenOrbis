using System.Runtime.InteropServices;

internal static class Program
{
    private const string Module = "/app0/plugins/storage.prx";

    [DllImport(Module, EntryPoint = "storage_add")]
    private static extern int Add(int left, int right);

    private static unsafe void TestModule()
    {
        foreach (string path in new[] { "../storage.prx", "/data/storage.prx", "/app0//plugins/storage.prx",
                     "plugins/../plugins/storage.prx", "plugins\\storage.prx", "plugins/missing.prx",
                     "plugins/invalid.prx", "/app0/eboot.bin" })
        {
            if (NativeLibrary.TryLoad(path, out _)) throw new Exception($"Unexpected library {path}");
        }
        try
        {
            NativeLibrary.Load("plugins/invalid.prx");
            throw new Exception("Invalid PRX loaded");
        }
        catch (DllNotFoundException e) when (e.Message.Contains("OpenOrbis", StringComparison.Ordinal)) { }
        nint module = NativeLibrary.Load("plugins/storage.prx");
        try
        {
            if (NativeLibrary.TryGetExport(module, "does_not_exist", out _)) throw new Exception("Bad symbol");
            var add = (delegate* unmanaged[Cdecl]<int, int, int>)NativeLibrary.GetExport(module, "storage_add");
            if (add(17, 25) != 42) throw new Exception("NativeLibrary call failed");
        }
        finally { NativeLibrary.Free(module); }
        if (Add(40, 2) != 42) throw new Exception("DllImport call failed");
        Console.WriteLine("STORAGE C# PRX NativeLibrary + DllImport = 42, invalid requests rejected");
    }

    private static int Main()
    {
        try
        {
            TestModule();
            Console.WriteLine("STORAGE C# PASS exit=0");
            return 0;
        }
        catch (Exception e)
        {
            Console.Error.WriteLine($"STORAGE C# FAIL {e}");
            return 1;
        }
    }
}
