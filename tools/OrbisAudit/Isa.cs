using Iced.Intel;
using static Guard;
using static Iced.Intel.CpuidFeature;

sealed class Isa
{
    // AMD Family 16h, with optional AVX requiring OSXSAVE/XCR0 at run time.
    // Keep this independent of CPUID on the build machine and emulator.
    static readonly HashSet<CpuidFeature> Allowed = [
        INTEL8086, INTEL186, INTEL286, INTEL386, INTEL486, X64,
        CPUID, CMOV, CX8, CMPXCHG16B, FPU, FPU287, FPU387, FXSR, MMX, MULTIBYTENOP, PAUSE,
        TSC, RDTSCP, CLFSH, PREFETCHW, SSE, SSE2, SSE3, SSSE3, SSE4_1, SSE4_2, SSE4A, POPCNT,
        AES, PCLMULQDQ, AVX, F16C, BMI1, LZCNT, MOVBE, XSAVE, XSAVEOPT
    ];

    readonly long[] counts = new long[Enum.GetValues<CpuidFeature>().Length];
    int instructions, fallback, invalid, uncertain, denied, fsLoads;
    readonly List<string> sites = [];

    public void Audit(Elf raw, Elf? orbis = null)
    {
        var sections = raw.Sections();
        var symbols = raw.Symbols(sections).ToArray();
        var code = sections.Where(s => s.IsCode).ToArray();
        if (orbis != null)
        {
            Check(raw.Entry == orbis.Entry, "entry points differ");
            Check(code.Any(s => raw.Entry >= s.Address && raw.Entry - s.Address < (ulong)s.Size), "missing entry code");
        }
        var featureMask = symbols.FirstOrDefault(s => s.Name == "g_requiredCpuFeatures");
        Check(featureMask != null || !code.Any(s => s.Name == "__managedcode"), "missing ILC required feature mask");
        if (featureMask != null)
        {
            // src/native/minipal/cpufeatures.h at 81b3306. Only AVX and AES
            // are eligible after checking the baseline in minipal.
            var section = sections[featureMask.Section];
            uint mask = raw.Data.U32(checked(section.Offset + (int)(featureMask.Address - section.Address)));
            Console.WriteLine($"ILC g_requiredCpuFeatures=0x{mask:x8}");
            Check((mask & ~0x101u) == 0, "ILC requires non-Jaguar CPU features");
        }

        // OELF merges read-only data into an executable PT_LOAD. Verify the
        // original bytes before using the finer-grained raw code boundaries.
        if (orbis != null)
        {
            foreach (var seg in orbis.Programs.Where(p => p.Type == Elf.Load && (p.Flags & 1) != 0))
            {
                int offset = raw.FileOffset(seg.Address, 1, true);
                Check(orbis.Data.Span(seg.Offset, seg.Size).SequenceEqual(raw.Data.Span(offset, seg.Size)),
                      "changed OELF executable segment");
            }
        }

        foreach (var s in code)
        {
            if (orbis != null)
                Check(raw.FileOffset(s.Address, s.Size, true) == s.Offset &&
                      orbis.Data.Span(orbis.FileOffset(s.Address, s.Size, true), s.Size)
                      .SequenceEqual(raw.Data.Span(s.Offset, s.Size)), $"unmapped or changed code {s.Name}");
            Scan(raw, s, symbols.Where(x => x.Section == s.Index).OrderBy(x => x.Address).ToArray());
        }
        Console.WriteLine($"ISA sections={string.Join(',', code.Select(s => s.Name))} codeBytes={code.Sum(s => s.Size)} " +
            $"decoded={instructions} linearOnly={fallback} fs0Loads={fsLoads} invalid={invalid} forbidden={denied} review={uncertain}");
        Console.WriteLine("FEATURES " + string.Join(' ', Enum.GetValues<CpuidFeature>()
            .Where(f => counts[(int)f] > 0).Select(f => $"{f}={counts[(int)f]}")));
        foreach (string site in sites.Distinct().Take(20)) Console.WriteLine(site);
        Check(instructions != 0 && denied == 0 && invalid == 0 && uncertain == 0, "ISA audit requires investigation");
    }

    void Scan(Elf raw, Section s, Symbol[] symbols)
    {
        var reader = new ByteArrayCodeReader(raw.Data.Bytes, s.Offset, s.Size);
        var decoder = Decoder.Create(64, reader);
        var covered = new bool[s.Size];
        var work = new Stack<int>();
        var addresses = symbols.Select(f => f.Address).ToArray();

        void Add(ulong address)
        {
            if (address >= s.Address && address - s.Address < (ulong)s.Size)
                work.Push((int)(address - s.Address));
        }

        string Describe(Instruction ins)
        {
            int index = Array.BinarySearch(addresses, ins.IP);
            if (index < 0) index = ~index - 1;
            return $"{s.Name}+0x{ins.IP - s.Address:x} { (index < 0 ? "?" : symbols[index].Name) } {ins}";
        }

        // The first four QUADs of link.x are the interpreter field and padding.
        if (raw.Programs.Length != 0 && s.Name == ".text" && s.Address == 0)
        {
            Check(raw.Data.StringAt(s.Offset, 32, 0) == Elf.Interpreter &&
                  !raw.Data.Span(s.Offset + Elf.Interpreter.Length, 32 - Elf.Interpreter.Length).ContainsAnyExcept((byte)0),
                  "unexpected .text prefix");
            Array.Fill(covered, true, 0, 32);
            Add(32);
        }
        else Add(s.Address);
        Add(raw.Entry);
        foreach (var sym in symbols)
        {
            if (sym.Type == 2) Add(sym.Address); // STT_FUNC, including address-taken functions.
            if (sym.Type == 1 && sym.Size > 0)
                Array.Fill(covered, true, checked((int)(sym.Address - s.Address)), sym.Size);
        }

        void Decode(int start, bool linear)
        {
            reader.Position = start;
            decoder.IP = s.Address + (ulong)start;
            while (reader.CanReadByte && !covered[reader.Position])
            {
                int pos = reader.Position;
                decoder.Decode(out var ins);
                if (linear && covered.AsSpan(pos, ins.Length).Contains(true))
                {
                    // A known branch target takes precedence over a guessed boundary.
                    reader.Position = ++pos;
                    decoder.IP = s.Address + (ulong)pos;
                    continue;
                }
                Array.Fill(covered, true, pos, ins.Length);
                if (ins.IsInvalid)
                {
                    if (++invalid <= 10) Console.WriteLine($"INVALID {Describe(ins)}");
                    if (!linear) break;
                    continue;
                }

                ++instructions;
                if (linear) ++fallback;
                foreach (var feature in ins.CpuidFeatures)
                {
                    counts[(int)feature]++;
                    if (Allowed.Contains(feature)) continue;
                    // ENDBR64 is a NOP on pre-CET processors.
                    if (feature == CET_IBT && ins.Mnemonic == Mnemonic.Endbr64) continue;
                    if (linear) ++uncertain;
                    else ++denied;
                    if (uncertain + denied <= 20)
                        Console.WriteLine($"{(linear ? "REVIEW" : "FORBIDDEN")} {feature} {Describe(ins)}");
                }
                if (ins.Mnemonic is Mnemonic.Cpuid or Mnemonic.Xgetbv)
                    sites.Add($"DISPATCH {Describe(ins)}");
                if (ins.SegmentPrefix is Register.FS or Register.GS)
                {
                    if (ins.SegmentPrefix == Register.FS && ins.Mnemonic == Mnemonic.Mov && ins.Op1Kind == OpKind.Memory &&
                        ins.MemoryBase == Register.None && ins.MemoryIndex == Register.None && ins.MemoryDisplacement64 == 0)
                        ++fsLoads;
                    else sites.Add($"TLS-REVIEW {Describe(ins)}");
                }

                if (linear) continue;
                if (ins.Op0Kind == OpKind.NearBranch64) Add(ins.NearBranchTarget);
                if (ins.FlowControl is not (FlowControl.Next or FlowControl.ConditionalBranch or
                                           FlowControl.Call or FlowControl.IndirectCall)) break;
            }
        }

        // Walk both sides of conditional branches. Then inspect the remaining
        // ranges, including switch cases, assembly thunks and possible inline
        // data. Unconfirmed non-Jaguar opcodes also fail closed, with REVIEW.
        while (work.TryPop(out int start)) Decode(start, false);
        for (int i = 0; i < covered.Length; ++i)
            if (!covered[i]) Decode(i, true);
    }
}
