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

record Segment(uint Type, uint Flags, int Offset, ulong Address, int Size, ulong MemorySize, ulong Alignment)
{
    public ulong FileEnd => checked(Address + (ulong)Size);
    public ulong End => checked(Address + MemorySize);
    public ulong PageEnd => checked(Address + ((MemorySize + 0x3fff) & ~0x3fffUL));
    public bool Contains(int offset, int length) =>
        offset >= Offset && length >= 0 && offset - Offset <= Size - length;
}

record Section(int Index, string Name, uint Type, ulong Flags, ulong Address, int Offset, int Size, int Link)
{
    public bool IsCode => Type == 1 && (Flags & 6) == 6 && Size > 0;
    public ulong End => checked(Address + (ulong)Size);
    public bool IsTls => (Flags & 0x400) != 0;
    public bool IsZeroFill => Type == 8; // SHT_NOBITS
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
    public const uint Load = 1, Dynamic = 2, Interp = 3, Tls = 7, Dynlib = 0x61000000, Relro = 0x61000010, GnuRelro = 0x6474e552;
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
            var s = new Segment(Data.U32(p), Data.U32(p + 4), Data.Size(p + 8), Data.U64(p + 16),
                                Data.Size(p + 32), Data.U64(p + 40), Data.U64(p + 48));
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

    public void CheckMappings(Elf raw)
    {
        // LLD's x86-64 local-exec TLS references are negative displacements
        // from the end of the block. An orphan section at an unaligned start
        // can consume extra bytes before the first variable. The pinned
        // converter forces p_align = 32 and the emulator rounds p_memsz only.
        var inputTls = raw.Programs.Where(s => s.Type == Tls).ToArray();
        var outputTls = Programs.Where(s => s.Type == Tls).ToArray();
        Check(inputTls.Length <= 1 && inputTls.Length == outputTls.Length, "unexpected PT_TLS count");
        if (inputTls.Length != 0)
        {
            var input = inputTls[0];
            var output = outputTls[0];
            ulong alignment = input.Alignment;
            // Stock OpenOrbis controls can have a zero-only 8-byte template.
            // Padding before zero-filled data is harmless if every TPOFF
            // stays aligned and within the allocated block. Nonzero bytes
            // must start at the same offset relative to the thread pointer.
            Check(alignment is > 0 and <= 16 && (alignment & (alignment - 1)) == 0 &&
                  input.Address % alignment == 0 && (ulong)input.Offset % alignment == 0 &&
                  input.MemorySize > 0 && input.MemorySize >= (ulong)input.Size &&
                  input.MemorySize % alignment == 0 && (input.Size == 0 || input.MemorySize % 32 == 0),
                  $"invalid raw PT_TLS layout (address=0x{input.Address:x}, bytes={input.MemorySize}, " +
                  $"alignment={input.Alignment}). Use the OpenOrbis linker script and TLS alignment <= 16");
            Check(output.Alignment == 32 && output.Address == input.Address &&
                  output.MemorySize == input.MemorySize && output.Size == input.Size &&
                  (ulong)output.Offset % alignment == 0 &&
                  Data.Span(output.Offset, output.Size).SequenceEqual(raw.Data.Span(input.Offset, input.Size)),
                  "changed OELF PT_TLS layout or initialization bytes");
            Console.WriteLine($"PT_TLS address=0x{output.Address:x} init={output.Size} " +
                              $"bytes={output.MemorySize} alignment={output.Alignment}");
        }
        // shadPS4 maps PT_LOAD and PT_SCE_RELRO using round_up(p_memsz, p_align).
        // create-fself can omit padding immediately before .bss from p_memsz.
        var maps = Programs.Where(s => s.Type is Load or Relro).OrderBy(s => s.Address).ToArray();
        ulong previousEnd = 0;
        foreach (var m in maps)
        {
            Check(m.Alignment == 0x4000 && (m.Address & 0x3fff) == 0 && (m.Offset & 0x3fff) == 0,
                  $"expected 16 KiB OELF alignment at 0x{m.Address:x}");
            Check(m.Address >= previousEnd && m.MemorySize >= (ulong)m.Size && (m.Flags & 4) != 0,
                  $"invalid or overlapping OELF mapping at 0x{m.Address:x}");
            previousEnd = m.PageEnd;
        }

        int count = 0, zeroFill = 0, tls = 0, pageTail = 0;
        foreach (var s in raw.Sections().Where(s => (s.Flags & 2) != 0 && s.Size != 0))
        {
            ++count;
            var range = $"{s.Name} [0x{s.Address:x},0x{s.End:x})";
            if (s.IsTls)
            {
                // .tbss belongs to each thread and may alias other virtual ranges in the ELF.
                ++tls;
                bool HasTemplate(Elf image) => image.Programs.Any(t => t.Type == Tls && t.Address <= s.Address &&
                    t.End >= s.End && (s.IsZeroFill ? t.FileEnd <= s.Address : t.FileEnd >= s.End));
                Check(HasTemplate(raw) && HasTemplate(this), $"unmapped PT_TLS template {range}");
                if (s.IsZeroFill) continue;
            }
            Check(raw.Programs.Any(p => p.Type == Load && p.Address <= s.Address && p.End >= s.End),
                  $"raw PT_LOAD does not cover {range}");
            var m = maps.SingleOrDefault(p => p.Address <= s.Address && s.Address < p.PageEnd)
                ?? throw new InvalidDataException($"missing OELF mapping for {range}");
            Check(s.End <= m.PageEnd, $"OELF mapping ends at 0x{m.PageEnd:x} before end of {range}");
            if ((s.Flags & 4) != 0)
                Check(m.Type == Load && (m.Flags & 1) != 0, $"non-executable OELF mapping for {range}");
            if (!s.IsTls && (s.Flags & 1) != 0)
            {
                bool relro = m.Type == Relro && (s.Name == ".got.plt" ||
                    raw.Programs.Any(p => p.Type == GnuRelro && p.Address <= s.Address && s.End <= p.End));
                Check(relro || (m.Type == Load && (m.Flags & 2) != 0), $"non-writable OELF mapping for {range}");
            }
            if (s.IsZeroFill)
            {
                ++zeroFill;
                Check(m.FileEnd <= s.Address, $"OELF file data overlaps zero-fill {range}");
                if (s.End > m.End) ++pageTail;
            }
            else
            {
                Check(s.End <= m.FileEnd, $"missing OELF file data for {range}");
                // create-fself fills in process parameters. The original dynamic table is
                // retained in RELRO, separate from the new SCE dynamic data.
                if (s.Name != ".data.sce_process_param")
                    Check(Data.Span(checked(m.Offset + (int)(s.Address - m.Address)), s.Size)
                          .SequenceEqual(raw.Data.Span(s.Offset, s.Size)), $"changed OELF file data for {range}");
            }
        }
        Console.WriteLine($"MAPPINGS alloc={count} zeroFill={zeroFill} tls={tls} pageTail={pageTail} pageSize=16384");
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
