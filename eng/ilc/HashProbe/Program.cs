using System;
using System.IO;
using System.Security.Cryptography;

internal static class Program
{
    private const string Empty = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
    private const string Abc = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    private const string TwoBlocks = "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1";

    private static int Main()
    {
        try
        {
            Verify([], Empty);
            Verify("abc"u8.ToArray(), Abc);
            Verify("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"u8.ToArray(), TwoBlocks);
            Console.WriteLine("HASH.CS PASS exit=0");
            return 0;
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine($"HASH.CS FAIL {ex.GetType().Name} {ex.Message} {ex.InnerException?.Message}");
            return 99;
        }
    }

    private static void Verify(byte[] payload, string expectedHex)
    {
        byte[] expected = Convert.FromHexString(expectedHex);
        Span<byte> output = stackalloc byte[32];
        if (!SHA256.HashData(payload).AsSpan().SequenceEqual(expected) ||
            SHA256.HashData(payload, output) != expected.Length || !output.SequenceEqual(expected))
            throw new InvalidDataException("SHA256.HashData failed");
        if (SHA256.TryHashData(payload, output[..31], out int written) || written != 0)
            throw new InvalidDataException("Short destination accepted");
        using var input = new MemoryStream(payload, writable: false);
        if (!SHA256.HashData(input).AsSpan().SequenceEqual(expected))
            throw new InvalidDataException("SHA256.HashData(Stream) failed");
        using var incremental = IncrementalHash.CreateHash(HashAlgorithmName.SHA256);
        int mid = payload.Length / 2;
        incremental.AppendData(payload, 0, mid);
        incremental.AppendData(payload.AsSpan(mid));
        if (!incremental.GetCurrentHash().AsSpan().SequenceEqual(expected) ||
            !incremental.GetHashAndReset().AsSpan().SequenceEqual(expected) ||
            Convert.ToHexStringLower(incremental.GetHashAndReset()) != Empty)
            throw new InvalidDataException("IncrementalHash snapshot or reset failed");
        Console.WriteLine($"HASH.CS SHA256 span, stream and incremental bytes={payload.Length} PASS");
    }
}
