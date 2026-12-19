using System.Text;
using System.Text.RegularExpressions;

// Clang folds the target layout expressions into a constant LLVM array.
// This reads only integers, with no target binary execution and no host ABI inference.
sealed class Output(Module module, List<Method> methods)
{
    readonly Definition[] defs = methods.SelectMany(m => m.Required()).Distinct().OrderBy(d => d.Name, StringComparer.Ordinal).ToArray();
    public int Count => defs.Count(d => !d.Incomplete);
    public int Fields => defs.Sum(d => d.Fields.Count + d.Bits.Count);
    public bool NeedsBitLayout => defs.Any(d => d.Bits.Count != 0);
    bool Shared(Definition d) => module.Emulator && module.Name switch {
        "SaveData" => d.Name is "OrbisSaveDataDirName" or "OrbisSaveDataMountPoint",
        "Net" => d.Name is "OrbisNetInAddr" or "OrbisNetEtherAddr",
        "ImeDialog" => d.Name != "OrbisImePositionAndForm",
        _ => false
    };
    string Aliases => string.Join('\n', defs.Where(Shared).Select(d =>
        $"using {d.Name} = OpenOrbis.{module.Class}.{d.Name};"));
    static bool IsBuffer(Member f) => f.Count > 0 && f.Type.Cs is
        "sbyte" or "byte" or "short" or "ushort" or "int" or "uint" or "long" or "ulong" or "float" or "double";

    public string Native(string include)
    {
        var c = new StringBuilder($$"""
            #include {{include}}
            #define CHECK(x) _Static_assert((x), #x)
            CHECK(sizeof(void *) == 8 && sizeof(long) == 8 && sizeof(long long) == 8);
            CHECK(sizeof(int) == 4 && sizeof(short) == 2 && sizeof(_Bool) == 1 && (char)-1 < 0);
            CHECK(sizeof(float) == 4 && sizeof(double) == 8 && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__);
            """).AppendLine();
        foreach (var method in methods)
        {
            var args = method.Args.Length == 0 ? "void" : string.Join(", ", method.Args.Select(a => a.Type.C));
            c.AppendLine($"CHECK(__builtin_types_compatible_p(__typeof__(&{method.Name}), {method.Result.C} (*)({args})));");
        }
        foreach (var t in methods.SelectMany(m => m.Signature).Concat(defs.SelectMany(d => d.Fields.Select(f => f.Type)))
                     .Where(t => t.Width > 0).DistinctBy(t => t.C))
        {
            c.AppendLine($"CHECK(sizeof({t.C}) == {t.Width});");
            if (t.Cs is not ("float" or "double") && !t.Pointer)
            {
                bool signed = t.Cs is "sbyte" or "short" or "int" or "long" or "nint";
                c.AppendLine($"CHECK(((({t.C})-1) < (({t.C})0)) == {(signed ? 1 : 0)});");
            }
        }
        var values = new List<string> { "0x4f4f" };
        foreach (var def in defs.Where(d => !d.Incomplete))
        {
            values.Add($"sizeof({def.C})");
            values.Add($"_Alignof({def.C})");
            if (def.Enum)
            {
                values.Add($"(({def.C})-1 < ({def.C})0)");
                values.AddRange(def.Values.Keys);
            }
            foreach (var f in def.Fields)
            {
                values.Add($"__builtin_offsetof({def.C}, {f.Name})");
                values.Add($"sizeof((({def.C} *)0)->{f.Name})");
            }
        }
        return c.AppendLine("const long long oo_target_layout[] = {").AppendLine("  " + string.Join(",\n  ", values))
            .AppendLine("};").ToString();
    }

    public void Layout(string ir)
    {
        var line = ir.Split('\n').Single(x => x.StartsWith("@oo_target_layout =", StringComparison.Ordinal));
        var data = new Queue<long>(Regex.Matches(line, @"\bi64 (-?\d+)").Select(m => long.Parse(m.Groups[1].Value)));
        int Read() => checked((int)data.Dequeue());
        if (Read() != 0x4f4f) throw new InvalidDataException("Unexpected LLVM target layout data");
        foreach (var d in defs.Where(d => !d.Incomplete))
        {
            d.Size = Read();
            d.Align = Read();
            if (d.Size <= 0 || d.Align is not (1 or 2 or 4 or 8) || d.Size % d.Align != 0)
                throw new InvalidDataException("Unsupported layout for " + d.Name);
            if (d.Enum)
            {
                d.Signed = Read() == 1;
                foreach (string key in d.Values.Keys.ToArray()) d.Values[key] = data.Dequeue();
            }
            foreach (var f in d.Fields)
            {
                f.Offset = Read();
                f.NativeSize = Read();
            }
        }
        if (data.Count != 0) throw new InvalidDataException("Extra target layout data");
        foreach (var d in defs)
        {
            foreach (var f in d.Fields)
            {
                if (f.Type.Size <= 0 || f.NativeSize != checked(f.Type.Size * (f.Count ?? 1)) ||
                    f.Offset < 0 || f.Offset + f.NativeSize > d.Size)
                    throw new InvalidDataException($"Unverified field {d.Name}.{f.Name}");
            }
            if (d.BitView && (d.Size != 4 || d.Align != 4 ||
                d.Fields is not [{ Name: "asuint", Offset: 0, Type.Cs: "uint" }]))
                throw new InvalidDataException("Unexpected OrbisGnmDrawFlags union layout");
        }
    }

    public void BitLayout(string dump)
    {
        foreach (var d in defs.Where(d => d.Bits.Count != 0))
        {
            var names = d.Bits.Keys.ToArray();
            foreach (var name in names)
            {
                // Single unsigned bit, unique in the target translation unit. No host bitfield assumptions.
                var match = Regex.Matches(dump, $@"(?m)^[ \t]*(\d+):([0-7])-\2[ \t]+\|[ \t]+unsigned int {name}\r?$").Single();
                int offset = int.Parse(match.Groups[1].Value);
                if (offset >= d.Size || d.Fields.Any(f => offset >= f.Offset && offset < f.Offset + f.NativeSize))
                    throw new InvalidDataException("Overlapping bitfield " + name);
                d.Bits[name] = (offset, int.Parse(match.Groups[2].Value));
            }
            if (d.Bits.Values.Distinct().Count() != names.Length)
                throw new InvalidDataException("Overlapping native bitfields " + d.Name);
        }
    }

    public string Managed()
    {
        var cs = new StringBuilder($$"""
            // <auto-generated by OpenOrbis.BindingGenerator/>
            // {{module.Profile}} ABI, {{module.Header}}, lib{{module.Library}}.so
            // x86_64-ps4-elf. Raw pointers, no automatic string, bool or delegate marshalling.
            using System.Runtime.CompilerServices;
            using System.Runtime.InteropServices;

            {{Aliases}}
            namespace {{module.Namespace}};

            public static unsafe partial class {{module.Class}}
            {
            """).AppendLine();
        foreach (var d in defs.Where(d => !Shared(d)))
        {
            if (d.Incomplete)
            {
                cs.AppendLine($"    // Incomplete {d.C}. Pointer target only. Never allocate, dereference or index this type.");
                cs.AppendLine($"    public readonly struct {d.Name} {{ }}").AppendLine();
                continue;
            }
            if (d.Enum)
            {
                string scalar = d.Size switch
                {
                    1 => d.Signed ? "sbyte" : "byte", 2 => d.Signed ? "short" : "ushort",
                    4 => d.Signed ? "int" : "uint", 8 => d.Signed ? "long" : "ulong",
                    _ => throw new InvalidDataException("Unsupported enum size " + d.Name)
                };
                cs.AppendLine($"    public enum {d.Name} : {scalar}").AppendLine("    {");
                foreach (var item in d.Values)
                    cs.AppendLine($"        @{item.Key} = unchecked(({scalar}){item.Value}L),");
            }
            else
            {
                cs.AppendLine($"    // {d.C}, sizeof = {d.Size}, alignof = {d.Align}");
                cs.AppendLine($"    [StructLayout(LayoutKind.Explicit, Size = {d.Size}, Pack = {d.Align})]");
                cs.AppendLine($"    public struct {d.Name}").AppendLine("    {");
                if (d.OpaqueStorage)
                {
                    string scalar = d.Align switch { 8 => "ulong", 4 => "uint", 2 => "ushort", _ => "byte" };
                    cs.AppendLine("        // Opaque pthread storage. The private marker preserves native alignment.");
                    cs.AppendLine($"        [FieldOffset(0)] private {scalar} _alignment;");
                }
                if (d.BitView)
                    cs.AppendLine("        // The public uint32_t view covers the complete union. No C bitfield accessors.");
                foreach (int offset in d.Bits.Values.Select(v => v.Offset).Distinct())
                    cs.AppendLine($"        [FieldOffset({offset})] private byte _flags{offset};");
                foreach (var (name, (offset, shift)) in d.Bits)
                {
                    int mask = 1 << shift;
                    cs.AppendLine($"        public bool @{name} {{ readonly get => (_flags{offset} & {mask}) != 0; set => _flags{offset} = (byte)((_flags{offset} & {255 - mask}) | (value ? {mask} : 0)); }}");
                }
                foreach (var f in d.Fields)
                {
                    string type = f.Type.Cs;
                    string field = $"[FieldOffset({f.Offset})] public";
                    if (f.Count == 0)
                    {
                        cs.AppendLine($"        // Trailing {type} array lives after the header. No inline elements.");
                        cs.AppendLine($"        public const int {f.Name}Offset = {f.Offset};");
                    }
                    else if (IsBuffer(f))
                        cs.AppendLine($"        {field} fixed {type} @{f.Name}[{f.Count}];");
                    else
                    {
                        if (f.Count != null)
                        {
                            cs.AppendLine($"        [InlineArray({f.Count})]");
                            cs.AppendLine($"        public struct {f.Name}Array {{ private {type} _element0; }}");
                            type = f.Name + "Array";
                        }
                        cs.AppendLine($"        {field} {type} @{f.Name};");
                    }
                }
            }
            cs.AppendLine("    }").AppendLine();
        }
        foreach (var method in methods)
        {
            string args = string.Join(", ", method.Args.Select(a => a.Type.Cs + " @" + a.Name));
            cs.AppendLine($"    // {method.Prototype}");
            cs.AppendLine($"    [DllImport(\"{module.Library}\", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]");
            cs.AppendLine($"    public static extern {method.Result.Cs} {method.Name}({args});").AppendLine();
        }
        return cs.AppendLine("}").ToString();
    }

    public string Tests()
    {
        var cs = new StringBuilder($$"""
            using System;
            using System.Runtime.CompilerServices;
            using System.Runtime.InteropServices;
            using static {{module.Namespace}}.{{module.Class}};
            {{Aliases}}

            static unsafe partial class Verify
            {
            """).AppendLine();
        string mod = module.Id;
        foreach (var d in defs.Where(d => !d.Incomplete))
        {
            cs.AppendLine("    [StructLayout(LayoutKind.Sequential)]");
            cs.AppendLine($"    struct Aligned_{mod}_{d.Name} {{ public byte First; public {d.Name} Value; }}");
        }
        cs.AppendLine($"    static void Check{mod}()").AppendLine("    {");
        cs.AppendLine("        static void Eq(long actual, long expected, string label) { if (actual != expected) throw new Exception($\"{label} {actual} != {expected}\"); }");
        cs.AppendLine($"        Eq(Array.FindAll(typeof({module.Namespace}.{module.Class}).GetMethods(System.Reflection.BindingFlags.DeclaredOnly | System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.Static), m => (m.Attributes & System.Reflection.MethodAttributes.PinvokeImpl) != 0).Length, {methods.Count}, \"{mod}.imports\");");
        foreach (var d in defs.Where(d => !d.Incomplete))
        {
            string id = d.Name, label = mod + "." + id;
            cs.AppendLine($"        Eq(sizeof({id}), {d.Size}, \"{label}.size\");");
            cs.AppendLine($"        Eq(RuntimeHelpers.IsReferenceOrContainsReferences<{id}>() ? 1 : 0, 0, \"{label}.blittable\");");
            cs.AppendLine($"        Aligned_{mod}_{id} v_{id} = default;");
            cs.AppendLine($"        Eq((byte*)&v_{id}.Value - (byte*)&v_{id}, {d.Align}, \"{label}.alignment\");");
            foreach (var (name, (offset, shift)) in d.Bits)
            {
                cs.AppendLine($"        v_{id}.Value.@{name} = true;");
                cs.AppendLine($"        Eq(((byte*)&v_{id}.Value)[{offset}], {1 << shift}, \"{label}.{name}.set\");");
                cs.AppendLine($"        v_{id}.Value.@{name} = false;");
                cs.AppendLine($"        Eq(((byte*)&v_{id}.Value)[{offset}], 0, \"{label}.{name}.clear\");");
            }
            foreach (var f in d.Fields)
            {
                if (f.Count == 0) continue;
                string addr = IsBuffer(f) ? "" : "&";
                cs.AppendLine($"        Eq((byte*){addr}v_{id}.Value.@{f.Name} - (byte*)&v_{id}.Value, {f.Offset}, \"{label}.{f.Name}.offset\");");
                string width = f.Count switch
                {
                    null => $"sizeof({f.Type.Cs})",
                    _ when IsBuffer(f) => $"sizeof({f.Type.Cs}) * {f.Count}",
                    _ => $"sizeof({id}.{f.Name}Array)"
                };
                cs.AppendLine($"        Eq({width}, {f.NativeSize}, \"{label}.{f.Name}.size\");");
            }
        }
        return cs.AppendLine("    }").AppendLine("}").ToString();
    }
}
