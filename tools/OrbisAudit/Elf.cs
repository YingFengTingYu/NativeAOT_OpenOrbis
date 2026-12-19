using System.Buffers.Binary;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using static Guard;

static class Guard
{
    public static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidDataException(message);
    }
}

enum Format { Object, Raw, Orbis }

record Segment(uint Type, uint Flags, int Offset, ulong Address, int Size)
{
    public bool Contains(int offset, int length) =>
        offset >= Offset && length >= 0 && offset - Offset <= Size - length;
}

record Section(int Index, string Name, uint Type, ulong Flags, ulong Address, int Offset, int Size, int Link)
{
    public bool IsCode => Type == 1 && (Flags & 6) == 6 && Size > 0;
}

record Symbol(string Name, int Type, int Section, ulong Address, int Size);

sealed class Image(string path)
{
    public readonly byte[] Bytes = File.ReadAllBytes(path);
    public ReadOnlySpan<byte> Span(int offset, int length) => Bytes.AsSpan(offset, length);
    public ushort U16(int p) => BinaryPrimitives.ReadUInt16LittleEndian(Span(p, 2));
    public uint U32(int p) => BinaryPrimitives.ReadUInt32LittleEndian(Span(p, 4));
    public ulong U64(int p) => BinaryPrimitives.ReadUInt64LittleEndian(Span(p, 8));
    public int Size(int p) => checked((int)U64(p));
    public string Hash => Convert.ToHexStringLower(SHA256.HashData(Bytes));

    public string StringAt(int start, int size, ulong index)
    {
        Check(index < (ulong)size, $"bad string table index 0x{index:x}");
        var data = Span(start, size)[(int)index..];
        int end = data.IndexOf((byte)0);
        Check(end >= 0, "unterminated ELF string");
        return Encoding.UTF8.GetString(data[..end]);
    }
}

// Only the raw lld output needs section headers. OpenOrbis looks up dynamic data
// relative to PT_SCE_DYNLIBDATA, even when llvm-readelf still finds a .dynstr.
sealed class Elf
{
    public const uint Load = 1, Dynamic = 2, Interp = 3, Dynlib = 0x61000000, Relro = 0x61000010;
    public const string Interpreter = "/libexec/ld-elf.so.1";
    public readonly Image Data;
    public readonly Segment[] Programs;
    public readonly ulong Entry;
    public readonly string[] Needed;
    public readonly int HeaderLength;

    public Elf(string path, Format format, string? toolchain = null)
    {
        Data = new Image(path);
        Check(Data.Span(0, 7).SequenceEqual("\u007fELF\u0002\u0001\u0001"u8) &&
              Data.U16(18) == 62 && Data.U32(20) == 1, "expected ELF64 little-endian x86-64");
        if (format == Format.Object)
        {
            Check(Data.U16(16) == 1, "expected relocatable ELF object");
            Programs = [];
            Needed = [];
            Console.WriteLine($"OBJECT sha256={Data.Hash} (pre-link diagnostics only)");
            return;
        }
        bool orbis = format == Format.Orbis;
        Check(orbis ? Data.U16(16) == 0xfe10 && Data.Bytes[7] == 9 :
              Data.U16(16) == 3 && Data.Bytes[7] is 0 or 9,
              orbis ? "expected Orbis FreeBSD ET_SCE_DYNEXEC" : "expected raw ET_DYN with System V or FreeBSD ABI");
        Check(Data.Size(32) == 64 && Data.U16(52) == 64 && Data.U16(54) == 56, "unexpected ELF header size");
        Entry = Data.U64(24);
        Programs = new Segment[Data.U16(56)];
        HeaderLength = 64 + Programs.Length * 56;
        for (int i = 0; i < Programs.Length; ++i)
        {
            int p = 64 + 56 * i;
            var s = new Segment(Data.U32(p), Data.U32(p + 4), Data.Size(p + 8), Data.U64(p + 16), Data.Size(p + 32));
            Data.Span(s.Offset, s.Size);
            Programs[i] = s;
        }

        var interp = Programs.Where(s => s.Type == Interp).ToArray();
        Check(interp.Length == (orbis ? 1 : 0), "unexpected PT_INTERP count");
        if (orbis)
        {
            var s = interp.Single();
            Check(s.Size == Interpreter.Length + 1 && Data.StringAt(s.Offset, s.Size, 0) == Interpreter &&
                  FileOffset(s.Address, s.Size) == s.Offset, "unexpected Orbis PT_INTERP");
        }

        var dyn = Programs.Single(s => s.Type == Dynamic);
        var tags = new List<(ulong Tag, ulong Value)>();
        for (int n = 0; ; n += 16)
        {
            Check(n <= dyn.Size - 16, "missing DT_NULL in PT_DYNAMIC");
            int p = dyn.Offset + n;
            ulong tag = Data.U64(p);
            if (tag == 0) break;
            Check(tag is not (15 or 29 or 0x6ffffffe or 0x6fffffff or 0x7ffffffd or 0x7fffffff),
                  $"unexpected search path, version or filter tag 0x{tag:x}");
            tags.Add((tag, Data.U64(p + 8)));
        }
        ulong One(ulong t) => tags.Single(x => x.Tag == t).Value;
        int strSize = checked((int)One(orbis ? 0x61000037u : 10u));
        int str;
        if (orbis)
        {
            var area = Programs.Single(s => s.Type == Dynlib);
            str = checked(area.Offset + (int)One(0x61000035));
            Check(area.Contains(dyn.Offset, dyn.Size) && area.Contains(str, strSize),
                  "PT_DYNAMIC or SCE string table outside PT_SCE_DYNLIBDATA");
        }
        else
        {
            str = FileOffset(One(5), strSize);
        }

        string[] Names(ulong tag) => tags.Where(x => x.Tag == tag)
            .Select(x => Data.StringAt(str, strSize, tag == 1 ? x.Value : (uint)x.Value)).ToArray();
        Needed = Names(1);
        Check(Needed.Length != 0, "no DT_NEEDED entries");
        var modules = Names(0x6100000f);
        var imports = Names(0x61000015);
        string suffix = orbis ? ".prx" : ".so";
        var names = new HashSet<string>(StringComparer.Ordinal);
        foreach (var library in Needed)
        {
            Check(library.EndsWith(suffix, StringComparison.Ordinal), $"unexpected DT_NEEDED {library}");
            string name = library[..^suffix.Length];
            Check(names.Add(name), $"duplicate DT_NEEDED {name}");
            if (toolchain != null)
                Check(File.Exists(Path.Combine(toolchain, "lib", name + ".so")), $"missing OpenOrbis stub for {name}");
        }
        foreach (string name in names.Concat(modules).Concat(imports))
            Check(Regex.IsMatch(name, @"\A(?:libkernel(?:_\w+)?|libSce[A-Za-z0-9_]+|libc_setjmp)\z",
                                RegexOptions.CultureInvariant), $"unexpected import {name}");
        Check(names.Contains("libkernel"), "missing libkernel");
        Check(orbis ? modules.Length > 0 && imports.Length > 0 :
              modules.Length == 0 && imports.Length == 0, "unexpected SCE import table");
        var strings = Data.Span(str, strSize);
        Check(strings.IndexOf("GLIBC_"u8) < 0 && strings.IndexOf("GLIBCXX_"u8) < 0, "GNU symbol version found");
        Console.WriteLine($"{(orbis ? "OELF" : "RAW")} sha256={Data.Hash} entry=0x{Entry:x} " +
            $"interp={(orbis ? Interpreter : "none")} needed={string.Join(',', Needed)}");
        if (orbis) Console.WriteLine($"SCE modules={string.Join(',', modules)} imports={string.Join(',', imports)}");
    }

    public int FileOffset(ulong address, int size, bool executable = false)
    {
        var seg = Programs.Single(s => s.Type == Load && (!executable || (s.Flags & 1) != 0)
            && address >= s.Address && s.Size >= size && address - s.Address <= (ulong)(s.Size - size));
        return checked(seg.Offset + (int)(address - seg.Address));
    }

    public Section[] Sections()
    {
        int offset = Data.Size(40);
        var sections = new Section[Data.U16(60)];
        int names = Data.U16(62);
        Check(Data.U16(58) == 64 && names < sections.Length, "raw ELF needs section headers");
        int table = checked(offset + names * 64);
        int strings = Data.Size(table + 24), size = Data.Size(table + 32);
        for (int i = 0; i < sections.Length; ++i)
        {
            int p = checked(offset + i * 64);
            sections[i] = new(i, Data.StringAt(strings, size, Data.U32(p)), Data.U32(p + 4), Data.U64(p + 8),
                Data.U64(p + 16), Data.Size(p + 24), Data.Size(p + 32), checked((int)Data.U32(p + 40)));
        }
        return sections;
    }

    public IEnumerable<Symbol> Symbols(Section[] sections)
    {
        var syms = sections.Single(s => s.Type == 2); // SHT_SYMTAB
        var names = sections[syms.Link];
        Check(syms.Size % 24 == 0 && names.Type == 3, "invalid symbol table");
        for (int p = syms.Offset; p < syms.Offset + syms.Size; p += 24)
        {
            if (Data.U16(p + 6) == 0) continue;
            yield return new(Data.StringAt(names.Offset, names.Size, Data.U32(p)), Data.Bytes[p + 4] & 15,
                             Data.U16(p + 6), Data.U64(p + 8), Data.Size(p + 16));
        }
    }

    public void CompareSelf(string path)
    {
        var self = new Image(path);
        Check(self.U32(0) == 0x1d3d154f && self.Size(16) == self.Bytes.Length, "invalid OpenOrbis SELF header");
        int count = self.U16(24);
        Check(self.Span(32 + count * 32, HeaderLength).SequenceEqual(Data.Span(0, HeaderLength)),
              "SELF embedded ELF or program headers differ from OELF");
        var expected = Enumerable.Range(0, Programs.Length)
            .Where(i => (Programs[i].Type is Load or Relro or Dynlib) && Programs[i].Size > 0).ToHashSet();
        int matches = 0;
        for (int i = 0; i < count; ++i)
        {
            int p = 32 + i * 32;
            ulong flags = self.U64(p);
            if ((flags & 0x800) == 0) continue; // Metadata, not an ELF segment.
            int id = (int)((flags >> 20) & 0xfff);
            Check((flags & 0xa) == 0 && expected.Remove(id), $"unexpected or encoded SELF segment {id}");
            var s = Programs[id];
            Check(self.Size(p + 16) == s.Size && self.Size(p + 24) == s.Size &&
                  self.Span(self.Size(p + 8), s.Size).SequenceEqual(Data.Span(s.Offset, s.Size)),
                  $"SELF segment {id} differs from OELF");
            ++matches;
        }
        Check(expected.Count == 0, "SELF missing loadable, RELRO or dynamic segments");
        Console.WriteLine($"SELF sha256={self.Hash} embeddedHeaders=match matchedSegments={matches}");
    }
}
