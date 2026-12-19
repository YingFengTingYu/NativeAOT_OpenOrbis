using System.Text.RegularExpressions;
using static Guard;

try
{
    if (args is ["--object", var path])
    {
        new Isa().Audit(new Elf(path, Format.Object));
        return 0;
    }
    if (args.Length < 3 || (args.Length - 3) % 2 != 0)
    {
        Console.Error.WriteLine("OrbisAudit raw.elf app.oelf eboot.bin [--map app.map] [--toolchain PS4Toolchain]");
        Console.Error.WriteLine("OrbisAudit --object app.o");
        return 2;
    }
    string? toolchain = Environment.GetEnvironmentVariable("OO_PS4_TOOLCHAIN");
    string? map = null;
    for (int i = 3; i < args.Length; i += 2)
    {
        switch (args[i])
        {
            case "--map": map = args[i + 1]; break;
            case "--toolchain": toolchain = args[i + 1]; break;
            default: throw new ArgumentException($"unknown option {args[i]}");
        }
    }
    var raw = new Elf(args[0], Format.Raw, toolchain);
    var orbis = new Elf(args[1], Format.Orbis, toolchain);
    Check(raw.Needed.Select(Path.GetFileNameWithoutExtension).ToHashSet()
          .SetEquals(orbis.Needed.Select(Path.GetFileNameWithoutExtension)), "DT_NEEDED mismatch");
    orbis.CheckMappings(raw);
    orbis.CompareSelf(args[2]);
    if (map != null)
        CheckMap(map, toolchain ?? throw new ArgumentException("set OO_PS4_TOOLCHAIN or use --toolchain with --map"));
    else Console.WriteLine("MAP absent (static archive provenance not checked)");
    new Isa().Audit(raw, orbis);
    Console.WriteLine("PASS OpenOrbis ELF, SELF and static Jaguar ISA checks");
    return 0;
}
catch (Exception e)
{
    Console.Error.WriteLine($"FAIL {e.Message}");
    return 1;
}

static void CheckMap(string map, string toolchain)
{
    var stubDir = Path.GetFullPath(Path.Combine(toolchain, "lib"));
    var comparison = OperatingSystem.IsWindows() ? StringComparison.OrdinalIgnoreCase : StringComparison.Ordinal;
    var inputs = new Regex(@"^\s*[a-fA-F0-9]+\s+[a-fA-F0-9]+\s+[a-fA-F0-9]+\s+\d+\s+(.+?\.(?:a|o))(?:\(.+\))?:\(");
    var runtimeFiles = new Regex(@"^(?:[Sg]?crt(?:begin|end|1|i|n)\w*\.o|lib(?:c|c\+\+|c\+\+abi|gcc(?:_eh)?|stdc\+\+|dl|m|pthread|rt|unwind|resolv|crypt|util|clang_rt\..+)\.a)$");
    var origins = new HashSet<string>();
    foreach (var line in File.ReadLines(map))
    {
        if (!line.Contains(":(", StringComparison.Ordinal)) continue;
        var match = inputs.Match(line);
        if (!match.Success) continue;
        string file = match.Groups[1].Value;
        if (!runtimeFiles.IsMatch(Path.GetFileName(file)) || !origins.Add(file)) continue;
        Check(string.Equals(Path.GetDirectoryName(Path.GetFullPath(file)), stubDir, comparison) && File.Exists(file),
              $"non-OpenOrbis C runtime input {file}");
    }
    string[] names = origins.Select(f => Path.GetFileName(f)).Order().ToArray();
    Check(names.Contains("libc.a") && names.Contains("crt1.o"), "map does not identify OpenOrbis libc.a and crt1.o");
    Console.WriteLine($"MAP OpenOrbis/lib/{string.Join(',', names)}");
}
