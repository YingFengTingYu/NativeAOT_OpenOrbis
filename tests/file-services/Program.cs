using System.IO.MemoryMappedFiles;

internal static class Program
{
    private static FileStream Open(string path, FileAccess mode = FileAccess.ReadWrite) =>
        new(path, FileMode.Open, mode, FileShare.ReadWrite | FileShare.Delete);

    private static void ExpectConflict(FileStream stream, long offset, long count)
    {
        try { stream.Lock(offset, count); }
        catch (IOException e) when (e.HResult == 35) { return; } // Orbis EAGAIN
        throw new Exception($"Missing lock conflict at {offset} for {count} bytes");
    }

    private static void TestLocks()
    {
        string path = Path.GetTempFileName();
        File.WriteAllBytes(path, new byte[16384]);
        using var other = Open(path);
        using (var owner = Open(path))
        {
            owner.Lock(8, 32);
            other.Lock(40, 1);
            ExpectConflict(other, 39, 1);
            owner.Unlock(16, 8);
            other.Lock(16, 8);
            ExpectConflict(other, 24, 1);
            ExpectConflict(other, 15, 1);
            other.Unlock(8, 2); // Unlock on another descriptor cannot release our lock.
            ExpectConflict(other, 8, 1);
            owner.Lock(100, 0);
            ExpectConflict(other, long.MaxValue - 1, 1);
            owner.Unlock(120, 0);
            other.Lock(120, 1);
            ExpectConflict(other, 119, 1);
            try { owner.Lock(-1, 1); throw new Exception("Negative position accepted"); }
            catch (ArgumentOutOfRangeException) { }
            using var unrelated = Open(Path.GetTempFileName());
            unrelated.Lock(0, 0);
        }
        other.Lock(0, 0);
        other.Unlock(0, 0);
        Console.WriteLine("LOCK C# adjacent, overlap, partial unlock, open-ended ranges and close PASS");

        using (var first = Open(path, FileAccess.Read))
        using (var second = Open(path, FileAccess.Read))
        {
            first.Lock(0, 64);
            second.Lock(0, 64);
            ExpectConflict(other, 0, 1);
            first.Unlock(0, 0);
            ExpectConflict(other, 0, 1);
        }
        other.Lock(0, 64);
        other.Unlock(0, 0);
        Console.WriteLine("LOCK C# shared readers and exclusive writer PASS");

        using (var owner = Open(path))
        {
            owner.Lock(0, 0);
            var map = MemoryMappedFile.CreateFromFile(owner, null, 0, MemoryMappedFileAccess.Read,
                HandleInheritability.None, leaveOpen: false);
            using var view = map.CreateViewAccessor(0, 16, MemoryMappedFileAccess.Read);
            ExpectConflict(other, 0, 1);
            map.Dispose();
            other.Lock(0, 1);
            other.Unlock(0, 0);
            if (view.ReadByte(0) != 0) throw new Exception("View invalid after owner close");
        }
        Console.WriteLine("LOCK C# released on close while a mapped view remains usable PASS");

        string oldName = Path.GetTempFileName();
        string newName = oldName + ".renamed";
        using (var locked = Open(oldName))
        {
            locked.Lock(16, 8);
            File.Move(oldName, newName);
            using var renamed = Open(newName);
            ExpectConflict(renamed, 17, 1);
            locked.Unlock(16, 8);
            renamed.Lock(17, 1);
        }
        Console.WriteLine("LOCK C# ownership across an open-file rename PASS");

        using var competitor = Open(path);
        using var start = new ManualResetEventSlim();
        int winners = 0, rejected = 0;
        Exception? failure = null;
        void Compete(FileStream stream)
        {
            start.Wait();
            try
            {
                stream.Lock(256, 128);
                Interlocked.Increment(ref winners);
            }
            catch (IOException e) when (e.HResult == 35) { Interlocked.Increment(ref rejected); }
            catch (Exception e) { Interlocked.CompareExchange(ref failure, e, null); }
        }
        var a = new Thread(() => Compete(other));
        var b = new Thread(() => Compete(competitor));
        a.Start();
        b.Start();
        start.Set();
        if (!a.Join(5000) || !b.Join(5000)) throw new Exception("Lock race timed out");
        if (failure is not null) throw failure;
        if (winners != 1 || rejected != 1) throw new Exception($"Lock race {winners} winners and {rejected} conflicts");
        Console.WriteLine("LOCK C# concurrent writers, one granted and one EAGAIN PASS");
    }

    private static int Main()
    {
        try
        {
            TestLocks();
            Console.WriteLine("FILE C# PASS exit=0");
            return 0;
        }
        catch (Exception e)
        {
            Console.Error.WriteLine($"FILE C# FAILED {e}");
            return 1;
        }
    }
}
