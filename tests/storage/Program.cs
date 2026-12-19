using System.IO.MemoryMappedFiles;
using System.Runtime.InteropServices;
using Access = System.IO.MemoryMappedFiles.MemoryMappedFileAccess;

internal static class Program
{
    private const string Module = "/app0/plugins/storage.prx";
    private const int Page = 16384;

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

    private static void TestReadOnly()
    {
        byte[] original = File.ReadAllBytes(Module);
        using var file = new FileStream(Module, FileMode.Open, FileAccess.Read, FileShare.Read);
        file.Position = 781;
        using var mmf = MemoryMappedFile.CreateFromFile(file, null, 0, Access.Read, HandleInheritability.None, true);
        using var view = mmf.CreateViewStream(Page + 5, 0, Access.Read);
        byte[] bytes = new byte[view.Length];
        view.ReadExactly(bytes);
        if (view.CanWrite || view.PointerOffset != 5 || file.Position != 781 ||
            !bytes.AsSpan().SequenceEqual(original.AsSpan(Page + 5))) throw new Exception("Read-only view changed");
        using var empty = mmf.CreateViewAccessor(file.Length, 0, Access.Read);
        if (empty.Capacity != 0) throw new Exception("EOF view is not empty");
        Console.WriteLine("STORAGE C# unaligned read-only view, EOF and cursor PASS");
    }

    private static void TestFile()
    {
        const string path = "/temp/storage.bin";
        byte[] original = new byte[Page * 3];
        for (int i = 0; i < original.Length; ++i) original[i] = (byte)(i * 31 + i / 97);
        File.WriteAllBytes(path, original);
        using (var mmf = MemoryMappedFile.CreateFromFile(path, FileMode.Open, null, 0, Access.ReadWrite))
        using (var rw = mmf.CreateViewAccessor(27, Page + 26))
        using (var ro = mmf.CreateViewAccessor(Page + 19, 120, Access.Read))
        {
            int offset = Page + 19 - 27;
            if (rw.ReadByte(offset) != original[Page + 19]) throw new Exception("Wrong initial data");
            rw.Write(offset, (byte)42);
            if (ro.ReadByte(0) != 42 || ro.CanWrite) throw new Exception("Views do not share data");
            mmf.Dispose();
            rw.Write(offset + 1, (byte)77);
            rw.Flush();
            if (ro.ReadByte(1) != 77) throw new Exception("Premature unmap");
        }
        original[Page + 19] = 42;
        original[Page + 20] = 77;
        if (!File.ReadAllBytes(path).AsSpan().SequenceEqual(original)) throw new Exception("Shared file flush failed");
        using (var mmf = MemoryMappedFile.CreateFromFile(path, FileMode.Open, null, 0, Access.CopyOnWrite))
        using (var copy = mmf.CreateViewAccessor(Page + 19, 19, Access.CopyOnWrite))
        {
            if (copy.ReadByte(0) != 42) throw new Exception("Wrong private copy");
            copy.Write(0, (byte)99);
            copy.Flush();
            if (copy.ReadByte(0) != 99) throw new Exception("Private write lost");
        }
        if (!File.ReadAllBytes(path).AsSpan().SequenceEqual(original)) throw new Exception("Private write leaked");
        Console.WriteLine("STORAGE C# shared file, deferred close, readback and private snapshot PASS");
    }

    private static void TestAnonymous()
    {
        using var mmf = MemoryMappedFile.CreateNew(null, Page * 2 + 7);
        using var first = mmf.CreateViewAccessor();
        using var second = mmf.CreateViewAccessor(Page + 19, 20, Access.Read);
        if (first.ReadByte(Page * 2 + 6) != 0 || second.ReadByte(0) != 0)
            throw new Exception("Anonymous memory not zero-filled");
        first.Write(Page + 19, 42);
        using var copy = mmf.CreateViewAccessor(Page + 19, 20, Access.CopyOnWrite);
        if (copy.ReadInt32(0) != 42) throw new Exception("Memory snapshot mismatch");
        copy.Write(0, 55);
        mmf.Dispose();
        first.Flush();
        first.Dispose();
        GC.Collect();
        if (second.ReadInt32(0) != 42 || copy.ReadInt32(0) != 55) throw new Exception("Anonymous lifetime failure");
        Console.WriteLine("STORAGE C# anonymous aliases, snapshot and GC PASS");
    }

    private static void TestBoundaries()
    {
        using (var zero = MemoryMappedFile.CreateNew(null, 89, Access.Read))
        using (var view = zero.CreateViewAccessor(0, 89, Access.Read))
        {
            for (int i = 0; i < view.Capacity; ++i)
                if (view.ReadByte(i) != 0) throw new Exception("Read-only memory not zero-filled");
        }
        const string path = "/temp/odd.bin";
        File.WriteAllBytes(path, [ 0, 22, 33 ]);
        using (var small = MemoryMappedFile.CreateFromFile(path, FileMode.Open, null, 0, Access.Read))
        using (var view = small.CreateViewAccessor(1, 2, Access.Read))
        {
            if (view.ReadByte(0) != 22 || view.ReadByte(1) != 33) throw new Exception("Read-only tail lost");
        }
        using (var small = MemoryMappedFile.CreateFromFile(path))
        {
            try
            {
                using var view = small.CreateViewAccessor();
                throw new Exception("Unsafe writable mapping across EOF");
            }
            catch (IOException e) when (e.HResult == 45) { }
            catch (NotSupportedException) { }
        }
        if (new FileInfo(path).Length != 3) throw new Exception("Unexpected file extension");
        Console.WriteLine("STORAGE C# read-only zeroes and short file boundaries PASS");
    }

    private static void TestTemporaryPaths()
    {
        if (Path.GetTempPath() != "/temp/" || Environment.GetEnvironmentVariables()["TMPDIR"] as string != "/temp")
            throw new Exception("Temporary mount is missing");
        var dir = Directory.CreateTempSubdirectory("storage-");
        if (!dir.Exists || !dir.FullName.StartsWith("/temp/storage-", StringComparison.Ordinal))
            throw new Exception("Wrong temporary directory");
        string file = Path.GetTempFileName();
        if (!file.StartsWith("/temp/tmp", StringComparison.Ordinal) || !file.EndsWith(".tmp", StringComparison.Ordinal) ||
            new FileInfo(file).Length != 0) throw new Exception("Wrong temporary file");
        File.WriteAllText(file, "data");
        string second = Path.GetTempFileName();
        if (file == second || File.ReadAllText(file) != "data") throw new Exception("Temporary file overwritten");
        string copy = Path.Combine(dir.FullName, "copy.bin");
        File.Copy(file, copy);
        try
        {
            File.Move(copy, second);
            throw new Exception("Move overwrote an existing file without permission");
        }
        catch (IOException) when (File.Exists(copy) && new FileInfo(second).Length == 0) { }
        File.Move(copy, second, overwrite: true);
        if (File.Exists(copy) || File.ReadAllText(second) != "data") throw new Exception("File move failed");
        Console.WriteLine("STORAGE C# copy, no-overwrite and explicit replace PASS");
        try
        {
            File.Delete(second);
            throw new Exception("Unexpected unlink success on the pinned Windows emulator");
        }
        catch (IOException e) when (e.HResult == 5 && File.ReadAllText(second) == "data")
        {
            Console.WriteLine("STORAGE C# delete rejected retained file with EIO");
        }
        Environment.SetEnvironmentVariable("TMPDIR", dir.FullName);
        try
        {
            string nested = Path.GetTempFileName();
            if (!File.Exists(nested) || Path.GetDirectoryName(nested) != dir.FullName)
                throw new Exception("Custom temporary directory ignored");
        }
        finally { Environment.SetEnvironmentVariable("TMPDIR", "/temp"); }
        Directory.CreateTempSubdirectory().Delete();
        Console.WriteLine("STORAGE C# temporary directory, unique files and custom TMPDIR PASS");

        DateTime read = DateTimeOffset.FromUnixTimeSeconds(1700000000).UtcDateTime;
        DateTime write = read.AddSeconds(20);
        File.SetLastAccessTimeUtc(file, read);
        File.SetLastWriteTimeUtc(file, write);
        if (File.GetLastAccessTimeUtc(file) != read || File.GetLastWriteTimeUtc(file) != write)
            throw new Exception("Wrong path timestamps");
        using var handle = File.OpenHandle(file, FileMode.Open, FileAccess.ReadWrite);
        File.SetLastWriteTimeUtc(handle, write.AddMinutes(1));
        File.SetLastAccessTimeUtc(handle, read.AddMinutes(1));
        if (File.GetLastAccessTimeUtc(handle) != read.AddMinutes(1) || File.GetLastWriteTimeUtc(handle) != write.AddMinutes(1))
            throw new Exception("Wrong handle timestamps");
        Console.WriteLine("STORAGE C# last access and last write by path and SafeFileHandle PASS");
    }

    private static void TestRepeatedUse()
    {
        Console.WriteLine("STORAGE C# memory reuse begin");
        for (int i = 0; i < 32; ++i)
        {
            using var map = MemoryMappedFile.CreateNew(null, Page + 81);
            using var first = map.CreateViewAccessor();
            using var second = map.CreateViewAccessor(Page + 1, 80);
            if (first.ReadInt32(Page + 1) != 0) throw new Exception("Stale backing data");
            first.Write(Page + 1, i + 1);
            if (second.ReadInt32(0) != i + 1) throw new Exception("Repeated shared mapping failed");
        }
        Console.WriteLine("STORAGE C# 32 memory map reuse cycles PASS");
    }

    private static int Main()
    {
        try
        {
            TestModule();
            TestTemporaryPaths();
            TestReadOnly();
            TestFile();
            TestAnonymous();
            TestBoundaries();
            TestRepeatedUse();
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
