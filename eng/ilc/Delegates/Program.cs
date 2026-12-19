using System;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Threading;

internal static unsafe class Program
{
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate int Transform(int value);

    [DllImport("__Internal", EntryPoint = "orbis_call")]
    private static extern int Apply(nint function, int value);

    [DllImport("__Internal", EntryPoint = "scePthreadCreate")]
    private static extern int Create(out nint thread, nint attr, delegate* unmanaged[Cdecl]<nint, nint> start, nint context, byte* name);

    [DllImport("__Internal", EntryPoint = "scePthreadJoin")]
    private static extern int Join(nint thread, out nint result);

    [ThreadStatic] private static int marker;
    private static int finalized;
    private sealed class Finalizable
    {
        ~Finalizable() => Interlocked.Increment(ref finalized);
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static void MakeFinalizable() => GC.KeepAlive(new Finalizable());

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    private static nint Worker(nint function)
    {
        if (marker != 0) return -1;
        marker = 13;
        byte[] live = new byte[8192];
        live[8191] = 61;
        GC.Collect();
        return live[8191] + Apply(function, 7);
    }

    private static int Main()
    {
        Console.WriteLine("DELEGATES entered");
        marker = 5;
        const int count = 1100; // cross the 1023-slot page boundary
        var keep = new Transform[count];
        var entries = new nint[count];
        for (int i = 0; i < count; ++i)
        {
            int bias = i * 3;
            keep[i] = value => value + bias + marker;
            entries[i] = Marshal.GetFunctionPointerForDelegate(keep[i]);
            if (entries[i] == 0 || entries[i] != Marshal.GetFunctionPointerForDelegate(keep[i])) return 11;
        }
        GC.Collect();
        for (int i = count - 1; i >= 0; --i)
        {
            Transform back = Marshal.GetDelegateForFunctionPointer<Transform>(entries[i]);
            if (!ReferenceEquals(back, keep[i]) || Apply(entries[i], i) != 4 * i + 6) return 12;
        }
        Console.WriteLine("DELEGATES 1100 captured delegates and GC PASS");
        fixed (byte* name = "reverse-call"u8)
        {
            if (Create(out nint thread, 0, &Worker, entries[1041], name) != 0) return 13;
            if (Join(thread, out nint result) != 0 || result != 61 + 7 + 1041 * 3 + 13 + 1 || marker != 5)
                return 14;
        }
        GC.KeepAlive(keep);
        Console.WriteLine("DELEGATES foreign thread, TLS and nested reverse call PASS");
        MakeFinalizable();
        GC.Collect();
        GC.WaitForPendingFinalizers();
        if (Volatile.Read(ref finalized) != 1) return 15;
        Console.WriteLine("DELEGATES finalizer PASS");
        Console.WriteLine("DELEGATES PASS exit=0");
        return 0;
    }
}
