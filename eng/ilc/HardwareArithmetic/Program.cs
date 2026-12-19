using System.Runtime.CompilerServices;
using System.Runtime.Intrinsics.X86;

// The raw double-width x64 instruction is not the C# / or % operator.
// It exercises the signal bridge even with explicit C# arithmetic checks.
#pragma warning disable SYSLIB5004
if (!X86Base.X64.IsSupported) return 10;
Console.WriteLine("HW.CS entered");
int cleanups = 0;
int passed = 0;

[MethodImpl(MethodImplOptions.NoInlining)]
static ulong Divide(ulong high, ulong low, ulong divisor)
{
    return X86Base.X64.DivRem(low, high, divisor).Quotient;
}

[MethodImpl(MethodImplOptions.NoInlining)]
void Check()
{
    if (Divide(0, 42, 3) != 14) throw new Exception("Bad quotient");
    try
    {
        _ = Divide(0, 42, 0);
        throw new Exception("Missing hardware divide exception");
    }
    catch (DivideByZeroException) { Interlocked.Increment(ref passed); }
    finally { Interlocked.Increment(ref cleanups); }
    try
    {
        _ = Divide(1, 0, 1);
        throw new Exception("Missing hardware overflow exception");
    }
    catch (OverflowException) { Interlocked.Increment(ref passed); }
    finally { Interlocked.Increment(ref cleanups); }
}

Check();
Console.WriteLine($"HW.CS main caught={passed} finally={cleanups}");
var thread = new Thread(() =>
{
    for (int i = 0; i < 12; i++) Check();
});
thread.Start();
thread.Join();
if (passed != 26 || cleanups != 26) return 11;
GC.Collect();
Check();
if (passed != 28 || cleanups != 28) return 12;
Console.WriteLine("HW.CS 28 integer faults caught, finally, thread and GC PASS");
Console.WriteLine("HW.CS PASS exit=0");
return 0;
