using OpenOrbis;

ulong start = Kernel.sceKernelGetProcessTime();
if (Kernel.sceKernelUsleep(2000) != 0 || Kernel.sceKernelGetProcessTime() <= start) return 31;
Console.WriteLine("GENERATED kernel clock advanced");

unsafe
{
    uint* state = stackalloc uint[256];
    new Span<uint>(state, 256).Clear();
    int words = GnmDriver.sceGnmDrawInitDefaultHardwareState350(state, 256);
    if (words <= 0 || words > 256 || state[0] == 0) return 32;
    Console.WriteLine($"GENERATED gnm words={words} first={state[0]:x8}");
}
Console.WriteLine("GENERATED C# PASS exit=0");
return 0;
