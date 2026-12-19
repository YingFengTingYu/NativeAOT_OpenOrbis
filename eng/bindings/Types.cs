using System.Text.Json;
using System.Text.RegularExpressions;

static class Ast
{
    public static bool Has(this JsonElement d, string key) => d.ValueKind == JsonValueKind.Object && d.TryGetProperty(key, out _);
    public static JsonElement Child(this JsonElement d, string key) =>
        d.ValueKind == JsonValueKind.Object && d.TryGetProperty(key, out var v) ? v : default;
    public static string Str(this JsonElement d, string key) => d.Child(key).ValueKind == JsonValueKind.String ? d.GetProperty(key).GetString()! : "";
    public static bool Flag(this JsonElement d, string key) => d.Child(key).ValueKind == JsonValueKind.True;
    public static string Kind(this JsonElement d) => d.Str("kind");
    public static string Type(this JsonElement d) => d.Child("type").Str("qualType");
    public static IEnumerable<JsonElement> Inner(this JsonElement d) =>
        d.Child("inner").ValueKind == JsonValueKind.Array ? d.GetProperty("inner").EnumerateArray() : [];
}

sealed class Unsupported(string reason) : Exception(reason);
record Ref(string Cs, string C, int Width, Definition? Decl = null, Ref[]? Dependencies = null)
{
    public bool Pointer => Cs.EndsWith('*') || Cs.StartsWith("delegate*", StringComparison.Ordinal);
    public int Size => Width != 0 ? Width : Decl?.Size ?? 0;
}

record Member(string Name, Ref Type, int? Count)
{
    public int Offset;
    public int NativeSize;
}

sealed class Definition(string name, string c, bool isEnum, bool incomplete)
{
    public string Name => name;
    public string C => c;
    public bool Enum => isEnum;
    public bool Incomplete => incomplete;
    public string? Error;
    public int Size, Align;
    public bool Signed;
    public List<Member> Fields = [];
    public Dictionary<string, (int Offset, int Shift)> Bits = [];
    public Dictionary<string, long> Values = [];
    public bool OpaqueStorage;
    public bool BitView;
}

record Parameter(string Name, Ref Type);
record Method(string Name, string Prototype, Ref Result, Parameter[] Args)
{
    public IEnumerable<Ref> Signature => Args.Select(a => a.Type).Prepend(Result);

    public IEnumerable<Definition> Required()
    {
        var seen = new HashSet<Definition>();
        var pending = new Stack<Ref>(Signature);
        while (pending.TryPop(out var t))
        {
            if (t.Dependencies != null)
                foreach (var dep in t.Dependencies) pending.Push(dep);
            if (t.Decl is not { } d || !seen.Add(d)) continue;
            if (d.Error != null) throw new Unsupported(d.Error);
            foreach (var field in d.Fields) pending.Push(field.Type);
            yield return d;
        }
    }
}

// C11 Clang AST only. Reject unfamiliar declarators rather than guessing a width
// or replacing typed pointers and callbacks with IntPtr.
sealed class Types
{
    readonly Dictionary<string, JsonElement> aliases = [], tags = [], byId = [];
    readonly Dictionary<string, Definition> resolved = [];
    readonly Dictionary<string, string> preferred = [];
    static readonly Regex Qualifiers = new(@"\b(?:const|restrict|volatile|__restrict|__restrict__)\b");
    static readonly Regex Callback = new(@"^(?<return>[^()]+)\(\s*\*\s*\)\((?<args>[^()]*)\)$");
    static readonly Regex ArrayType = new(@"^(.+)\[(\d+)\]$");

    public Types(JsonElement[] decls)
    {
        static IEnumerable<JsonElement> WithTags(IEnumerable<JsonElement> items)
        {
            foreach (var item in items)
            {
                yield return item;
                if (item.Kind() == "RecordDecl")
                    foreach (var child in WithTags(item.Inner().Where(x => x.Kind() is "RecordDecl" or "EnumDecl")))
                        yield return child;
            }
        }
        foreach (var d in WithTags(decls))
        {
            string name = d.Str("name");
            if (d.Kind() == "TypedefDecl" && name != "")
            {
                aliases[name] = d;
                if (name.StartsWith("Orbis", StringComparison.Ordinal)) preferred.TryAdd(d.Type(), name);
            }
            if (d.Kind() is not ("RecordDecl" or "EnumDecl")) continue;
            byId[d.Str("id")] = d;
            string key = (d.Kind() == "EnumDecl" ? "enum" : d.Str("tagUsed")) + " " + name;
            if (name != "" && (!tags.ContainsKey(key) || d.Flag("completeDefinition") || d.Has("inner")))
                tags[key] = d;
        }
    }

    public Method Method(JsonElement d)
    {
        var proto = d.Type();
        int p = proto.IndexOf('(');
        if (p < 0 || !proto.EndsWith(')') || proto.Contains("__attribute__"))
            throw new Unsupported("unsupported function declarator or calling convention");
        var ret = Map(proto[..p].TrimEnd());
        var parameters = d.Inner().Where(x => x.Kind() == "ParmVarDecl")
            .Select((x, i) => new Parameter(x.Str("name") is { Length: > 0 } n ? n : $"arg{i}", Map(x.Type()))).ToArray();
        if (parameters.Length == 0 && !proto.EndsWith("(void)", StringComparison.Ordinal))
            throw new Unsupported("no explicit void prototype");
        var method = new Method(d.Str("name"), proto, ret, parameters);
        foreach (var type in method.Signature)
        {
            if (type.Decl is { Enum: false } && !type.Pointer && type.Cs != "OrbisGnmDrawFlags")
                throw new Unsupported("unchecked by-value aggregate ABI");
        }
        _ = method.Required().Count();
        return method;
    }

    Ref Map(string raw, string? prefer = null, int depth = 0)
    {
        if (depth > 32) throw new Unsupported("recursive typedef");
        var t = Regex.Replace(Qualifiers.Replace(raw, ""), @"\s+", " ").Trim();
        if (t.EndsWith('*'))
        {
            var value = Map(t[..^1].TrimEnd(), null, depth + 1);
            return new(value.Cs + "*", raw, 8, value.Decl, value.Dependencies);
        }
        if (Callback.Match(t) is { Success: true } cb)
        {
            var args = cb.Groups["args"].Value.Trim();
            if (args.Length == 0 || args.Contains("...")) throw new Unsupported("callback lacks a fixed prototype");
            var types = new List<Ref>();
            if (args != "void") types.AddRange(args.Split(',').Select(s => Map(s.Trim(), null, depth + 1)));
            types.Add(Map(cb.Groups["return"].Value.Trim(), null, depth + 1));
            if (types.Any(a => a.Decl is { Enum: false } && !a.Pointer)) throw new Unsupported("by-value callback aggregate");
            string signature = string.Join(", ", types.Select(a => a.Cs));
            return new($"delegate* unmanaged[Cdecl]<{signature}>", raw, 8, null, types.ToArray());
        }

        Ref? primitive = t switch
        {
            "void" => new("void", raw, 0),
            "char" or "signed char" => new("sbyte", raw, 1),
            "unsigned char" or "bool" or "_Bool" => new("byte", raw, 1),
            "short" => new("short", raw, 2),
            "unsigned short" => new("ushort", raw, 2),
            "int" => new("int", raw, 4),
            "unsigned int" => new("uint", raw, 4),
            "long" or "long long" => new("long", raw, 8),
            "unsigned long" or "unsigned long long" => new("ulong", raw, 8),
            "float" => new("float", raw, 4),
            "double" => new("double", raw, 8),
            "intptr_t" or "ssize_t" or "ptrdiff_t" => new("nint", raw, 8),
            "uintptr_t" or "size_t" => new("nuint", raw, 8),
            _ => null
        };
        if (primitive != null) return primitive;
        if (aliases.TryGetValue(t, out var alias))
        {
            string label = prefer ?? t;
            var tag = alias.Inner().Select(i => i.Child("ownedTagDecl")).FirstOrDefault(i => i.Has("id"));
            if (tag.Has("id") && byId.TryGetValue(tag.Str("id"), out var decl) && decl.Str("name") == "")
                return Record(decl, label, t) with { C = raw };
            return Map(alias.Type(), label, depth + 1) with { C = raw };
        }
        if (tags.TryGetValue(t, out var found))
        {
            string label = prefer ?? preferred.GetValueOrDefault(t) ?? found.Str("name");
            return Record(found, label, t) with { C = raw };
        }
        throw new Unsupported(t.Contains(" at ") ? "anonymous nested declaration" : "unsupported C type " + t);
    }

    Ref Record(JsonElement decl, string name, string c)
    {
        string id = decl.Str("id");
        if (resolved.TryGetValue(id, out var known))
        {
            if (known.Error != null) throw new Unsupported(known.Error);
            return new(known.Name, c, 0, known);
        }
        bool isEnum = decl.Kind() == "EnumDecl";
        var type = new Definition(name, c, isEnum, !isEnum && !decl.Flag("completeDefinition"));
        resolved[id] = type;
        try
        {
            if (isEnum)
            {
                foreach (var value in decl.Inner().Where(x => x.Kind() == "EnumConstantDecl"))
                    type.Values.Add(value.Str("name"), 0);
                if (type.Values.Count == 0) throw new Unsupported("incomplete C enum");
            }
            var fields = decl.Inner().Where(x => x.Kind() == "FieldDecl").ToArray();
            foreach (var field in fields)
            {
                string fname = field.Str("name"), ftype = field.Type();
                if (field.Flag("isBitfield"))
                {
                    if (fname.Length == 0) continue; // Alignment or unnamed padding only.
                    if (name == "OrbisKernelVirtualQueryInfo" && ftype == "unsigned int" &&
                        field.Inner().Single().Str("value") == "1")
                    {
                        type.Bits.Add(fname, default);
                        continue;
                    }
                    throw new Unsupported("named C bitfields in " + name);
                }
                if (fname.Length == 0)
                {
                    if (name != "OrbisGnmDrawFlags") throw new Unsupported("anonymous record field in " + name);
                    type.BitView = true; // The same union has a complete public uint32_t view.
                    continue;
                }
                if (fname == "__u" && ftype.StartsWith("union (unnamed union at ", StringComparison.Ordinal)
                    && fields.Length == 1 && c.StartsWith("pthread_", StringComparison.Ordinal))
                {
                    type.OpaqueStorage = true; // Platform-owned pthread implementation storage.
                    continue;
                }
                int? count = null;
                if (ArrayType.Match(ftype) is { Success: true } array)
                {
                    count = int.Parse(array.Groups[2].Value);
                    ftype = array.Groups[1].Value;
                    if (count == 0 && fname != "iso_packet_desc") throw new Unsupported("zero-sized C array");
                }
                var fieldType = Map(ftype);
                if (!fieldType.Pointer && fieldType.Decl is { Incomplete: true })
                    throw new Unsupported("incomplete record field in " + name);
                type.Fields.Add(new(fname, fieldType, count));
            }
            if (!isEnum && !type.Incomplete && !type.OpaqueStorage && type.Fields.Count == 0)
                throw new Unsupported("record without representable fields");
        }
        catch (Unsupported e) { type.Error = e.Message; throw; }
        return new(name, c, 0, type);
    }
}
