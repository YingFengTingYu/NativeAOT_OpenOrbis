using System;
using System.Runtime.InteropServices;

internal static class Program
{
    private static int Main()
    {
        Console.WriteLine("PLATFORM entered");
        if (!OperatingSystem.IsOSPlatform("openorbis") ||
            !RuntimeInformation.IsOSPlatform(OSPlatform.Create("OPENORBIS")) ||
            OperatingSystem.IsLinux() || OperatingSystem.IsFreeBSD() ||
            RuntimeInformation.IsOSPlatform(OSPlatform.Linux) || RuntimeInformation.IsOSPlatform(OSPlatform.FreeBSD))
            return 21;
        if (RuntimeInformation.RuntimeIdentifier != "openorbis-x64" ||
            RuntimeInformation.ProcessArchitecture != Architecture.X64 ||
            RuntimeInformation.OSArchitecture != Architecture.X64 || !Environment.Is64BitOperatingSystem)
            return 22;
        Console.WriteLine($"PLATFORM rid={RuntimeInformation.RuntimeIdentifier} runtime={RuntimeInformation.FrameworkDescription}");
        OperatingSystem os = Environment.OSVersion;
        Console.WriteLine($"PLATFORM system={RuntimeInformation.OSDescription} os={os} page={Environment.SystemPageSize}");
        if (!RuntimeInformation.OSDescription.StartsWith("Orbis ", StringComparison.Ordinal) ||
            os.Platform != PlatformID.Unix || os.Version.Major == 0 ||
            !OperatingSystem.IsOSPlatformVersionAtLeast("OpenOrbis", os.Version.Major, os.Version.Minor) ||
            Environment.SystemPageSize != 16384)
            return 23;
        try
        {
            _ = Guid.NewGuid();
            return 24;
        }
        catch (PlatformNotSupportedException)
        {
            Console.WriteLine("PLATFORM unsupported secure entropy PASS");
        }
        Console.WriteLine("PLATFORM PASS exit=0");
        return 0;
    }
}
