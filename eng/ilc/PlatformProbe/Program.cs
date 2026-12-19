using System;
using System.Security.Cryptography;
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
        RandomNumberGenerator.Fill(Span<byte>.Empty);
        byte[] buffer = new byte[] { 1, 2, 3 };
        try
        {
            RandomNumberGenerator.Fill(buffer);
            return 25;
        }
        catch (PlatformNotSupportedException)
        {
            if (buffer[0] != 1 || buffer[1] != 2 || buffer[2] != 3) return 26;
            Console.WriteLine("PLATFORM RandomNumberGenerator.Fill unsupported PASS");
        }
        using RandomNumberGenerator rng = RandomNumberGenerator.Create();
        try
        {
            rng.GetBytes(buffer);
            return 27;
        }
        catch (PlatformNotSupportedException)
        {
            Console.WriteLine("PLATFORM RandomNumberGenerator.Create().GetBytes unsupported PASS");
        }
        if (AesGcm.IsSupported) return 28;
        try
        {
            using RSA rsa = RSA.Create();
            return 29;
        }
        catch (PlatformNotSupportedException)
        {
            Console.WriteLine("PLATFORM unsupported native cryptography PASS");
        }
        Console.WriteLine("PLATFORM PASS exit=0");
        return 0;
    }
}
