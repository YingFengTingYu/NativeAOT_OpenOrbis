using System.Net;
using System.Net.Sockets;

static void Require(bool test, string name)
{
    if (!test) throw new InvalidOperationException(name);
}

try
{
    Console.WriteLine("NET.CS entered");
    Require(Socket.OSSupportsIPv4 && !Socket.OSSupportsIPv6 && !Socket.OSSupportsUnixDomainSockets, "families");
    Require((await Dns.GetHostAddressesAsync("localhost")).Contains(IPAddress.Loopback), "resolver");
    Console.WriteLine("NET.CS IPv4 localhost and family detection PASS");
    using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(20));
    var ct = timeout.Token;
    var listener = new TcpListener(IPAddress.Loopback, 0);
    listener.Start();
    var endpoint = (IPEndPoint)listener.LocalEndpoint;
    using var client = new TcpClient(AddressFamily.InterNetwork);
    var accepting = listener.AcceptTcpClientAsync(ct);
    await client.ConnectAsync(endpoint.Address, endpoint.Port, ct);
    using var peer = await accepting;
    listener.Stop();
    client.NoDelay = true;
    client.ReceiveTimeout = 5000;
    client.SendTimeout = 5000;
    Require(client.NoDelay && client.Connected && client.Client.RemoteEndPoint!.Equals(endpoint) &&
        client.Client.LocalEndPoint!.Equals(peer.Client.RemoteEndPoint), "tcp addresses");
    Console.WriteLine("NET.CS TCP connect/accept options PASS");

    var data = new byte[4099];
    var copy = new byte[data.Length];
    var a = client.GetStream();
    var b = peer.GetStream();
    using (var cancel = new CancellationTokenSource(70))
    {
        try
        {
            _ = await a.ReadAsync(copy, cancel.Token);
            return 31;
        }
        catch (OperationCanceledException) when (cancel.IsCancellationRequested) { }
    }
    Require(!client.Client.Poll(2000, SelectMode.SelectRead), "idle poll");
    for (int i = 0; i < 64; i++)
    {
        for (int j = 0; j < data.Length; j++) data[j] = (byte)(i + j * 3);
        var reading = b.ReadExactlyAsync(copy, ct);
        await a.WriteAsync(data, ct);
        await reading;
        Require(data.AsSpan().SequenceEqual(copy), "payload");
        await b.WriteAsync(data.AsMemory(0, 27), ct);
        Require(client.Client.Poll(1_000_000, SelectMode.SelectRead) && client.Available >= 1, "poll/available");
        await a.ReadExactlyAsync(copy.AsMemory(0, 27), ct);
        Require(data.AsSpan(0, 27).SequenceEqual(copy.AsSpan(0, 27)), "response");
    }
    peer.Client.Shutdown(SocketShutdown.Send);
    Require(await a.ReadAsync(copy, ct) == 0, "EOF");
    Console.WriteLine("NET.CS TCP cancellation, 64 round trips, polling and EOF PASS");

    using var receiver = new UdpClient(new IPEndPoint(IPAddress.Loopback, 0));
    using var sender = new UdpClient(AddressFamily.InterNetwork);
    var datagram = receiver.ReceiveAsync(ct);
    Require(await sender.SendAsync(data, (IPEndPoint)receiver.Client.LocalEndPoint!, ct) == data.Length, "UDP send");
    var result = await datagram;
    Require(result.RemoteEndPoint.Address.Equals(IPAddress.Loopback) &&
        result.Buffer.AsSpan().SequenceEqual(data), "UDP loopback");
    Console.WriteLine("NET.CS UDP datagram and sender endpoint PASS");
    using var refused = new TcpClient(AddressFamily.InterNetwork);
    try
    {
        await refused.ConnectAsync(endpoint.Address, endpoint.Port, ct);
        return 32;
    }
    catch (SocketException ex) when (ex.SocketErrorCode == SocketError.ConnectionRefused)
    {
        Console.WriteLine("NET.CS connection refused PASS");
    }
    Console.WriteLine("NET.CS PASS exit=0");
    return 0;
}
catch (Exception ex)
{
    Console.Error.WriteLine($"NET.CS FAIL {ex}");
    return 99;
}
