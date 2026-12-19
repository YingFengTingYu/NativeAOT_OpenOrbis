using System;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Threading;

internal static unsafe class Program
{
    [DllImport("__Internal", EntryPoint = "orbis_log")]
    private static extern int NativeLog(byte* message);

    [DllImport("__Internal", EntryPoint = "orbis_call")]
    private static extern int NativeCall(delegate* unmanaged[Cdecl]<int, int> callback, int value);

    [ThreadStatic] private static int tls;
    [ThreadStatic] private static byte[]? tlsObject;
    private static int workerResult;
    private static int parentId;
    private static int callbackCount;

    private static void Log(ReadOnlySpan<byte> message)
    {
        // Callers use UTF-8 string literals, which have a trailing NUL.
        fixed (byte* z = message)
            NativeLog(z);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int Plus(int a, int b) => checked(a + b);

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static T Identity<T>(T value) => value;

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static WeakReference MakeGarbage()
    {
        var garbage = new byte[1024][];
        for (int i = 0; i < garbage.Length; i++)
            garbage[i] = new byte[4096];
        return new WeakReference(garbage);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static bool CollectAndCheck()
    {
        var keep = new byte[4096];
        for (int i = 0; i < keep.Length; i++)
            keep[i] = (byte)(i * 7 + 3);
        var weak = MakeGarbage();
        int before = GC.CollectionCount(GC.MaxGeneration);
        GC.Collect(GC.MaxGeneration, GCCollectionMode.Forced, blocking: true, compacting: true);
        if (GC.CollectionCount(GC.MaxGeneration) <= before || weak.IsAlive)
            return false;
        for (int i = 0; i < keep.Length; i++)
            if (keep[i] != (byte)(i * 7 + 3))
                return false;
        GC.KeepAlive(keep);
        return true;
    }

    private static void Worker()
    {
        Log("MANAGED worker entered"u8);
        if (tls != 0 || tlsObject is not null || Environment.CurrentManagedThreadId == parentId)
            return;
        tls = 17;
        tlsObject = new byte[] { 61 };
        GC.Collect();
        workerResult = tls + tlsObject[0];
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static void ThrowFromAnotherFrame() => throw new InvalidOperationException("smoke");

    [UnmanagedCallersOnly(CallConvs = new[] { typeof(CallConvCdecl) })]
    private static int Callback(int value)
    {
        callbackCount++;
        return Plus(value, tls);
    }

    private static int Main()
    {
        Log("MANAGED entered"u8);
        if (Plus(13, 29) != 42)
            return 10;
        Log("MANAGED methods PASS"u8);
        if (!CollectAndCheck())
            return 11;
        Log("MANAGED gc PASS"u8);
        parentId = Environment.CurrentManagedThreadId;
        tls = 31;
        tlsObject = new byte[] { 7 };
        var worker = new Thread(Worker);
        worker.Start();
        if (!worker.Join(15000))
            return 12;
        if (workerResult != 78 || tls != 31 || tlsObject[0] != 7)
            return 13;
        Log("MANAGED thread tls PASS"u8);

        int stage = 0;
        try
        {
            ThrowFromAnotherFrame();
        }
        catch (InvalidOperationException e) when (e.Message == "smoke")
        {
            stage = 1;
        }
        finally
        {
            stage += 2;
        }
        if (stage != 3)
            return 14;
        Log("MANAGED exception PASS"u8);
        if (Identity(29L) != 29L || !ReferenceEquals(Identity(tlsObject), tlsObject))
            return 15;
        Log("MANAGED generic PASS"u8);

        if (NativeCall(&Callback, 10) != 42 || callbackCount != 1)
            return 16;
        Log("MANAGED callback PASS"u8);
        Log("MANAGED PASS exit=0"u8);
        return 0;
    }
}
