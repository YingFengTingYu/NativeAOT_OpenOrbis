using System;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

internal static unsafe class Program
{
    [DllImport("__Internal", EntryPoint = "orbis_log")]
    private static extern int NativeLog(byte* message);

    private static void Log(ReadOnlySpan<byte> message)
    {
        fixed (byte* z = message)
            NativeLog(z);
    }

    private static volatile int step = 1;
    private static delegate* managed<int, int, int> next;

    // NoInlining blocks implicit tailcalls in NativeAOT. Pass the entry by
    // address to keep these methods alive without disabling optimization.
    private static int TailSelf(int n, int acc) =>
        n == 0 ? acc : TailSelf(n - 1, acc + step);
    private static int TailIndirect(int n, int acc) =>
        n == 0 ? acc : next(n - 1, acc + step);

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int Run(delegate* managed<int, int, int> entry, int n) => entry(n, 0);

    private interface IMap { T Apply<T>(T value); }
    private class Map : IMap
    {
        public int Calls;
        public virtual T Apply<T>(T value) { Calls++; return value; }
    }
    private sealed class Derived : Map
    {
        public override T Apply<T>(T value) { Calls += 3; return value; }
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static T ThroughInterface<T>(IMap map, T value) => map.Apply(value);

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static T ThroughClass<T>(Map map, T value) => map.Apply(value);

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static Func<T, T> Bind<T>(IMap map) => map.Apply<T>;

    private static int Main()
    {
        Log("TAIL entered"u8);
        next = &TailIndirect;
        if (Run(&TailSelf, 512) != 512 || Run(&TailIndirect, 512) != 512) return 51;
        Log("TAIL direct and indirect PASS"u8);
        var map = new Map();
        var derived = new Derived();
        var value = new object();
        if (ThroughInterface(map, 42) != 42 || ThroughInterface(derived, 42) != 42 ||
            ThroughClass(map, value) != value || ThroughClass(derived, value) != value)
            return 52;
        var first = Bind<int>(map);
        var second = Bind<object>(derived);
        GC.Collect();
        if (first(42) != 42 || second(value) != value || map.Calls != 3 || derived.Calls != 9)
            return 53;
        Log("TAIL generic virtual dispatch and delegates PASS"u8);
        try { _ = ThroughInterface(null!, value); return 54; } catch (NullReferenceException) { }
        try { _ = ThroughClass(null!, 42); return 55; } catch (NullReferenceException) { }
        try { _ = Bind<int>(null!); return 56; } catch (NullReferenceException) { }
        Log("TAIL null receivers PASS"u8);
        Log("TAIL PASS exit=0"u8);
        return 0;
    }
}
