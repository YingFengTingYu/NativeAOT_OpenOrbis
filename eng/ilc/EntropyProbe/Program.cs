using System.Security.Cryptography;

try
{
    if (!args.SequenceEqual(new[] { "keep", "two words" })) return 1;
    Console.WriteLine("ENTROPY.CS arguments preserved");
    var a = Guid.NewGuid();
    var b = Guid.NewGuid();
    if (a == Guid.Empty || a == b || a.Version != 4 || b.Version != 4) return 2;
    using var rng = RandomNumberGenerator.Create();
    byte[] first = new byte[65539], second = new byte[first.Length];
    RandomNumberGenerator.Fill(first);
    rng.GetBytes(second);
    if (first.AsSpan().SequenceEqual(second) || !first.AsSpan().ContainsAnyExcept((byte)0) ||
        !second.AsSpan().ContainsAnyExcept((byte)0)) return 3;
    var ids = await Task.WhenAll(Enumerable.Range(0, 8).Select(_ =>
        Task.Run(() => Enumerable.Range(0, 1024).Select(_ => Guid.NewGuid()).ToArray())));
    if (ids.SelectMany(x => x).Distinct().Count() != 8192) return 4;
    Console.WriteLine("ENTROPY.CS Guid v4, two 65539-byte reads and 8192 parallel GUIDs PASS");
    Console.WriteLine("ENTROPY.CS PASS exit=0");
    return 0;
}
catch (Exception e)
{
    Console.Error.WriteLine($"ENTROPY.CS failed {e}");
    return 99;
}
