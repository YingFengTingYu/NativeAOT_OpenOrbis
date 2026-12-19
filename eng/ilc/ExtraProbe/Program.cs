using System.IO.MemoryMappedFiles;
using System.Net;
using System.Net.Sockets;
using System.Runtime.InteropServices;

try
{
    Console.WriteLine("EXTRA.CS entered");
    foreach (var endpoint in new[] {
        new IPEndPoint(IPAddress.Parse("192.0.2.17"), 12345),
        new IPEndPoint(IPAddress.Parse("fe80::b5%3"), 54321) })
    {
        var address = endpoint.Serialize();
        var decoded = endpoint.Create(address);
        if (!endpoint.Equals(decoded)) return 11;
        Console.WriteLine($"EXTRA.CS endpoint={decoded} size={address.Size} PASS");
    }

    if (Socket.OSSupportsIPv4 || Socket.OSSupportsIPv6 || Socket.OSSupportsUnixDomainSockets) return 12;
    try
    {
        using var socket = new Socket(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp);
        return 13;
    }
    catch (SocketException ex) when (ex.SocketErrorCode == SocketError.AddressFamilyNotSupported)
    {
        Console.WriteLine("EXTRA.CS sockets disabled, got AddressFamilyNotSupported");
    }
    catch (PlatformNotSupportedException)
    {
        Console.WriteLine("EXTRA.CS sockets disabled, got PlatformNotSupportedException");
    }

    const string name = "no-dynamic-libraries-on-openorbis";
    if (NativeLibrary.TryLoad(name, out _)) return 14;
    try
    {
        _ = NativeLibrary.Load(name);
        return 15;
    }
    catch (DllNotFoundException ex) when (ex.Message.Contains("OpenOrbis", StringComparison.Ordinal))
    {
        Console.WriteLine("EXTRA.CS dynamic load rejected, OpenOrbis diagnostic present");
    }

    string temp = $"/temp/mapping-{Environment.TickCount64}.bin";
    File.WriteAllBytes(temp, new byte[16384]);
    var mode = UnixFileMode.UserRead | UnixFileMode.UserWrite;
    try
    {
        File.SetUnixFileMode(temp, mode);
        if (File.GetUnixFileMode(temp) != mode) return 17;
        Console.WriteLine("EXTRA.CS chmod persisted");
    }
    catch (IOException ex) when (ex.HResult == 45)
    {
        Console.WriteLine("EXTRA.CS chmod rejected unsupported mode with ENOTSUP");
    }
    try
    {
        using var mapped = MemoryMappedFile.CreateFromFile(temp, FileMode.Open, null, 0, MemoryMappedFileAccess.Read);
        using var view = mapped.CreateViewAccessor(0, 0, MemoryMappedFileAccess.Read);
        return 16;
    }
    catch (IOException ex) when (ex.HResult == 45)
    {
        Console.WriteLine($"EXTRA.CS file-backed mapping rejected, IOException HResult={ex.HResult}");
    }
    catch (NotSupportedException ex)
    {
        Console.WriteLine($"EXTRA.CS file-backed mapping rejected, {ex.GetType().Name}");
    }
    Console.WriteLine("EXTRA.CS PASS exit=0");
    return 0;
}
catch (Exception e)
{
    Console.Error.WriteLine($"EXTRA.CS FAIL {e.GetType().Name} {e.Message} {e.InnerException?.Message}");
    return 99;
}
