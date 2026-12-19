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

    private static volatile int divisor;
    private static int evaluations;
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int Numerator() { evaluations++; return 42; }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int Div32(int a, int b) => a / b;
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int Mod32(int a, int b) => a % b;
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static long Div64(long a, long b) => a / b;
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static long Mod64(long a, long b) => a % b;
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static uint UDiv32(uint a, uint b) => a / b;
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static uint UMod32(uint a, uint b) => a % b;
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static ulong UDiv64(ulong a, ulong b) => a / b;
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static ulong UMod64(ulong a, ulong b) => a % b;
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int VolatileDiv() => Numerator() / divisor;
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static double DivFloat(double a, double b) => a / b;
    [MethodImpl(MethodImplOptions.NoInlining)]
    private static long Checked(int n, long a, long b)
    {
        checked
        {
            switch (n)
            {
                case 13: return a + b;
                case 14: return a - b;
                case 15: return a * b;
                case 16: return (int)a;
                case 17: return (uint)a;
                case 18: return -a;
                default: throw new ArgumentOutOfRangeException();
            }
        }
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static long Invoke(int n)
    {
        switch (n)
        {
            case 0: return Div32(42, 0);
            case 1: return Mod32(42, 0);
            case 2: return Div64(42, 0);
            case 3: return Mod64(42, 0);
            case 4: return UDiv32(42, 0);
            case 5: return UMod32(42, 0);
            case 6: return (long)UDiv64(42, 0);
            case 7: return (long)UMod64(42, 0);
            case 8: return VolatileDiv();
            case 9: return Div32(int.MinValue, -1);
            case 10: return Mod32(int.MinValue, -1);
            case 11: return Div64(long.MinValue, -1);
            case 12: return Mod64(long.MinValue, -1);
            case 13: return Checked(n, long.MaxValue, 1);
            case 14: return Checked(n, long.MinValue, 1);
            case 15: return Checked(n, long.MaxValue, 2);
            case 16: return Checked(n, long.MaxValue, 0);
            case 17: return Checked(n, -1, 0);
            case 18: return Checked(n, long.MinValue, 0);
            default: throw new ArgumentOutOfRangeException();
        }
    }

    private static int Main()
    {
        Log("ARITH entered"u8);
        divisor = 6;
        if (Div32(-33, 4) != -8 || Mod32(-33, 4) != -1 ||
            Div32(-33, -1) != 33 || Mod32(-33, -1) != 0 ||
            Div64(long.MinValue, 1) != long.MinValue || Mod64(long.MinValue, 1) != 0 ||
            Div64(-short.MaxValue, -1) != short.MaxValue || Mod64(-1, -1) != 0 ||
            UDiv32(uint.MaxValue, 2) != int.MaxValue || UMod32(uint.MaxValue, 2) != 1 ||
            UDiv64(ulong.MaxValue, 2) != long.MaxValue || UMod64(ulong.MaxValue, 2) != 1 ||
            VolatileDiv() != 7 || evaluations != 1 || Checked(15, -6, 7) != -42 ||
            !double.IsPositiveInfinity(DivFloat(1, 0)) || !double.IsNaN(DivFloat(0, 0)))
            return 150;
        Log("ARITH valid integers and IEEE controls PASS"u8);
        divisor = 0;
        int zeros = 0, overflows = 0, finalized = 0;
        for (int i = 0; i < 19; i++)
        {
#if OVERFLOW_FIRST
            int n = (i + 9) % 19;
#else
            int n = i;
#endif
            try
            {
                _ = Invoke(n);
                return 151 + n;
            }
            catch (DivideByZeroException)
            {
                if (n >= 9) return 170;
                zeros++;
            }
            catch (OverflowException)
            {
                if (n < 9) return 171;
                overflows++;
            }
            finally
            {
                finalized++;
            }
            if (n == 8) Log("ARITH divide by zero PASS"u8);
            if (n == 12) Log("ARITH signed division overflow PASS"u8);
            if (n == 18) Log("ARITH checked overflow PASS"u8);
        }
        if (zeros != 9 || overflows != 10 || finalized != 19 || evaluations != 2)
            return 172;
        Log("ARITH PASS exit=0"u8);
        return 0;
    }
}
