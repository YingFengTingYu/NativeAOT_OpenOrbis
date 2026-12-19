using System;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Threading;

// All worker back edges below contain only managed arithmetic and volatile
// accesses. The collector must suspend the worker without Unix signals.
internal static unsafe class Program
{
    [DllImport("__Internal", EntryPoint = "orbis_log")]
    private static extern int Log(byte* message);

    private static volatile int request, observed, stop;
    private static int result;

    private static void Print(ReadOnlySpan<byte> message)
    {
        fixed (byte* z = message)
            Log(z);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static byte[] MakeRoot() => new byte[] { 0xA7, 0x93 };

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static void Spin()
    {
        byte[] root = MakeRoot();
        while (stop == 0)
            observed = request;
        result = root[0] + root[1];
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static void MultiEntry()
    {
        byte[] root = MakeRoot();
        if ((request & 1) != 0)
            goto Odd;
    Even:
        observed = request;
        if (stop != 0)
            goto Exit;
        if ((request & 1) == 0)
            goto Even;
    Odd:
        observed = request;
        if (stop == 0)
            goto Even;
    Exit:
        result = root[0] + root[1];
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int RecurA(int n) => n == 0 ? 0 : RecurB(n - 1) + 1;

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int RecurB(int n) => n == 0 ? 0 : RecurA(n - 1) + 1;

    private static bool TryCollect(ThreadStart action)
    {
        request = observed = stop = result = 0;
        var worker = new Thread(action);
        worker.Start();
        int generation = GC.MaxGeneration;
        int before = GC.CollectionCount(generation);
        for (int iteration = 1; iteration <= 8; iteration++)
        {
            request = iteration;
            while (observed != iteration)
                Thread.Yield();
            GC.Collect(generation, GCCollectionMode.Forced, blocking: true, compacting: true);
        }
        stop = 1;
        return worker.Join(15000) && result == 314 && GC.CollectionCount(generation) >= before + 8;
    }

    private static int Main()
    {
        Print("POLL entered"u8);
        if (RecurA(80) != 80)
            return 20;
        Print("POLL recursion PASS"u8);
        if (!TryCollect(Spin))
            return 21;
        Print("POLL busy spin 8 GC PASS"u8);
        if (!TryCollect(MultiEntry))
            return 22;
        Print("POLL multi-entry 8 GC PASS"u8);
        Print("POLL PASS exit=0"u8);
        return 0;
    }
}
