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

    if (!Socket.OSSupportsIPv4 || Socket.OSSupportsIPv6 || Socket.OSSupportsUnixDomainSockets) return 12;
    using (var socket = new Socket(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp))
    {
        socket.Bind(new IPEndPoint(IPAddress.Loopback, 0));
        socket.Listen(1);
        if (socket.LocalEndPoint is not IPEndPoint { Port: > 0 }) return 13;
        Console.WriteLine("EXTRA.CS IPv4 listener and unsupported family checks PASS");
    }

    const string name = "not-an-application-prx";
    if (NativeLibrary.TryLoad(name, out _)) return 14;
    try
    {
        _ = NativeLibrary.Load(name);
        return 15;
    }
    catch (DllNotFoundException ex) when (ex.Message.Contains("OpenOrbis", StringComparison.Ordinal))
    {
        Console.WriteLine("EXTRA.CS invalid module rejected, OpenOrbis diagnostic present");
    }

    string temp = $"/temp/mapping-{Environment.TickCount64}.bin";
    byte[] file = new byte[16384];
    file[1023] = 42;
    File.WriteAllBytes(temp, file);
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
    using (var mapped = MemoryMappedFile.CreateFromFile(temp, FileMode.Open, null, 0, MemoryMappedFileAccess.Read))
    using (var view = mapped.CreateViewAccessor(1023, 100, MemoryMappedFileAccess.Read))
    {
        if (view.ReadByte(0) != 42 || view.CanWrite || view.Capacity != 100) return 16;
        Console.WriteLine("EXTRA.CS file-backed read-only mapping PASS");
    }
    Console.WriteLine("EXTRA.CS PASS exit=0");
    return 0;
}
catch (Exception e)
{
    Console.Error.WriteLine($"EXTRA.CS FAIL {e.GetType().Name} {e.Message} {e.InnerException?.Message}");
    return 99;
}
