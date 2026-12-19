using System;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Runtime.Intrinsics;
using System.Runtime.Intrinsics.X86;
using System.Threading;

internal static unsafe class Program
{
    [DllImport("__Internal", EntryPoint = "orbis_log")]
    private static extern int NativeLog(byte* message);

    private static void Log(ReadOnlySpan<byte> message)
    {
        fixed (byte* z = message)
            NativeLog(z);
    }

    private interface ITarget { int Call(int n); }
    private class Target : ITarget
    {
        public int Field = 1;
        public virtual int Call(int n) => n;
        [MethodImpl(MethodImplOptions.NoInlining)]
        public int Direct(int n) => n;
    }
    private sealed class Other : Target
    {
        public override int Call(int n) => n + 1;
    }

    // Keep enough distinct targets alive to exercise real indirect dispatch.
    private sealed class Third : Target { public override int Call(int n) => n + 2; }
    private sealed class Fourth : Target { public override int Call(int n) => n + 3; }
    private sealed class Fifth : Target { public override int Call(int n) => n + 4; }

    [StructLayout(LayoutKind.Explicit)]
    private sealed class Wide
    {
        [FieldOffset(8192)] public int Field;
    }

    private static int sideEffects;

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int SideEffect() => ++sideEffects;

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int FieldGet(Target target) => target.Field;
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int FieldSet(Target target) => target.Field = SideEffect();
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int WideGet(Wide target) => target.Field;
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int StringLength(string value) => value.Length;
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int ArrayLength(int[] array) => array.Length;
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int ArrayGet(int[] array) => array[SideEffect() - 1];
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int ArraySet(int[] array) => array[0] = SideEffect();
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int DirectCall(Target target) => target.Direct(SideEffect());
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int VirtualCall(Target target) => target.Call(SideEffect());
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int InterfaceCall(ITarget target) => target.Call(SideEffect());
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int DelegateCall(Func<int, int> callback) => callback(SideEffect());
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int RefGet(ref int location) => location;
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int AtomicAdd(ref int location) => Interlocked.Increment(ref location);

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static Vector128<double> LoadHigh(Vector128<double> input, double* p) => Sse2.LoadHigh(input, p);
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static void StoreHigh(double* p, Vector128<double> input) => Sse2.StoreHigh(p, input);
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int MatrixLength(int[,] matrix) => matrix.GetLength(1);
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int MatrixGet(int[,] matrix) => matrix[0, 0];
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int MatrixSet(int[,] matrix) => matrix[0, 0] = 42;
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static Type GetRuntimeType(object value) => value.GetType();
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static void CompareExchange(ref object value) => Interlocked.CompareExchange(ref value, new object(), null);
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static void Exchange(ref object value) => Interlocked.Exchange(ref value, new object());

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int Invoke(int which)
    {
        switch (which)
        {
            case 0: return FieldGet(null!);
            case 1: return WideGet(null!);
            case 2: return StringLength(null!);
            case 3: return ArrayLength(null!);
            case 4: return RefGet(ref Unsafe.NullRef<int>());
            case 5: return AtomicAdd(ref Unsafe.NullRef<int>());
            case 6: return FieldSet(null!);
            case 7: return ArrayGet(null!);
            case 8: return ArraySet(null!);
            case 9: return DirectCall(null!);
            case 10: return VirtualCall(null!);
            case 11: return InterfaceCall(null!);
            case 12: return DelegateCall(null!);
            case 13: _ = LoadHigh(Vector128<double>.Zero, null); return 0;
            case 14: StoreHigh(null, Vector128<double>.Zero); return 0;
            case 15: return MatrixLength(null!);
            case 16: return MatrixGet(null!);
            case 17: return MatrixSet(null!);
            case 18: _ = GetRuntimeType(null!); return 0;
            case 19: CompareExchange(ref Unsafe.NullRef<object>()); return 0;
            case 20: Exchange(ref Unsafe.NullRef<object>()); return 0;
            default: throw new ArgumentOutOfRangeException();
        }
    }

    private static int Main()
    {
        Log("NULL entered"u8);
        var target = new Target();
        var other = new Other();
        var array = new[] { 41 };
        if (FieldGet(target) != 1 || WideGet(new Wide { Field = 2 }) != 2 ||
            StringLength("foo") != 3 || ArrayLength(array) != 1 ||
            RefGet(ref array[0]) != 41 || AtomicAdd(ref array[0]) != 42 ||
            ArrayGet(array) != 42 || FieldSet(target) != 2 || ArraySet(array) != 3 ||
            DirectCall(target) != 4 || VirtualCall(target) != 5 || VirtualCall(other) != 7 ||
            InterfaceCall(target) != 7 || InterfaceCall(other) != 9 ||
            DelegateCall(n => n) != 9 || array[0] != 3 || target.Field != 2 ||
            VirtualCall(new Third()) != 12 || InterfaceCall(new Fourth()) != 14 ||
            VirtualCall(new Fifth()) != 16)
            return 100;
        double scalar = 0;
        var vector = Vector128.Create(1.25, 2.75);
        StoreHigh(&scalar, vector);
        var matrix = new int[2, 2];
        object reference = target;
        CompareExchange(ref reference);
        if (reference != target || scalar != 2.75 || LoadHigh(vector, &scalar)[1] != scalar ||
            MatrixLength(matrix) != 2 || MatrixSet(matrix) != 42 || MatrixGet(matrix) != 42 ||
            GetRuntimeType(reference) != typeof(Target))
            return 141;
        Exchange(ref reference);
        if (reference == target) return 142;
        Log("NULL non-null controls PASS"u8);

        int caught = 0, finalized = 0;
        for (int i = 0; i < 21; i++)
        {
            sideEffects = 0;
            try
            {
                _ = Invoke(i);
                return 101 + i;
            }
            catch (NullReferenceException)
            {
                caught++;
                if (sideEffects != (i >= 6 && i <= 12 ? 1 : 0))
                    return 150 + i;
            }
            finally
            {
                finalized++;
            }
            if (i == 5) Log("NULL loads and atomics PASS"u8);
            if (i == 8) Log("NULL fields and arrays PASS"u8);
            if (i == 12) Log("NULL dispatch and side effects PASS"u8);
            if (i == 14) Log("NULL SSE2 memory operands PASS"u8);
        }
        if (caught != 21 || finalized != 21)
            return 140;
        Log("NULL matrix and object references PASS"u8);
        Log("NULL PASS exit=0"u8);
        return 0;
    }
}
