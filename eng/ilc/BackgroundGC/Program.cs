using System.Runtime;
using System.Diagnostics;

try
{
    Console.WriteLine($"BGC entered latency={GCSettings.LatencyMode} server={GCSettings.IsServerGC}");
    if (GCSettings.IsServerGC) return 11;
    // Keep the live LOH above the workstation collector's 4 MiB BGC
    // threshold even when the mutator replaces every original reference.
    var live = new byte[16 * 1024 * 1024];
    live[0] = 42;
    live[^1] = 17;
    var roots = new byte[16384][];
    for (int i = 0; i < roots.Length; i++) roots[i] = new byte[1024];
    GC.Collect(2, GCCollectionMode.Forced, blocking: true, compacting: true);
    GC.Collect(2, GCCollectionMode.Forced, blocking: true, compacting: true);
    if (GC.GetGeneration(roots) != 2) return 12;
    int stop = 0;
    int writes = 0;
    var worker = new Thread(() =>
    {
        int i = 0;
        while (Volatile.Read(ref stop) == 0)
        {
            int slot = i++ & (roots.Length - 1);
            byte[] next = new byte[256];
            next[0] = (byte)slot;
            next[255] = (byte)(slot >> 8);
            Volatile.Write(ref roots[slot], next);
            if ((i & 255) == 0)
            {
                Volatile.Write(ref writes, i);
                Thread.Sleep(1);
            }
        }
    }) { IsBackground = true };
    worker.Start();
    try
    {
        if (!SpinWait.SpinUntil(() => Volatile.Read(ref writes) >= roots.Length, 5000)) return 13;
        var clock = Stopwatch.StartNew();
        for (int round = 0; round < 10; round++)
        {
            // A non-blocking request is ignored while an earlier background
            // sweep is still running (gc/interface.cpp). Synchronize first.
            GC.Collect(2, GCCollectionMode.Forced, blocking: true, compacting: false);
            long index = GC.GetGCMemoryInfo(GCKind.Background).Index;
            int before = Volatile.Read(ref writes);
            GC.Collect(2, GCCollectionMode.Forced, blocking: false, compacting: false);
            GCMemoryInfo result;
            do
            {
                Thread.Sleep(1);
                result = GC.GetGCMemoryInfo(GCKind.Background);
                if (clock.ElapsedMilliseconds > 18000)
                {
                    Console.WriteLine($"BGC timeout round={round} last={result.Index} lastAny={GC.GetGCMemoryInfo().Index}");
                    return 14;
                }
            } while (result.Index <= index || Volatile.Read(ref writes) <= before);
            if (!result.Concurrent || result.Generation != 2) return 15;
            Console.WriteLine($"BGC round={round} index={result.Index} concurrent={result.Concurrent} writes={writes}");
            for (int i = 0; i < roots.Length; i++)
            {
                var value = Volatile.Read(ref roots[i]);
                if (value.Length != 256 || value[0] != (byte)i || value[255] != (byte)(i >> 8)) return 16;
            }
        }
    }
    finally
    {
        Volatile.Write(ref stop, 1);
        worker.Join();
    }
    GC.Collect(2, GCCollectionMode.Forced, blocking: true, compacting: true);
    if (GC.GetGCMemoryInfo(GCKind.FullBlocking).Concurrent) return 17;
    GC.KeepAlive(roots);
    if (live[0] != 42 || live[^1] != 17) return 18;
    Console.WriteLine("BGC concurrent Gen2 collections and write barriers PASS");
    Console.WriteLine("BGC PASS exit=0");
    return 0;
}
catch (Exception ex)
{
    Console.Error.WriteLine($"BGC FAIL {ex}");
    return 99;
}
