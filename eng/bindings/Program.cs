using System.Collections.Concurrent;
using System.Diagnostics;
using System.Globalization;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;

record Row(string Module, string Header, string Symbol, string Reason)
{
    static string Q(string s) => s.IndexOfAny([',', '"', '\n', '\r']) < 0 ? s : "\"" + s.Replace("\"", "\"\"") + "\"";
    public string Csv => string.Join(',', Q(Module), Q(Header), Q(Symbol), Q(Reason));
}

record Module(string Name)
{
    public string Header => $"orbis/{Name}.h";
    public string Library => Name.StartsWith("lib", StringComparison.Ordinal) ? Name[3..] : "Sce" + Name;
    public string Class => Name == "libkernel" ? "Kernel" : Name;
    public bool Manual => Name is "Pad" or "AudioOut" or "UserService" or "SystemService" or "VideoOut";
    public bool Guest => Name is "Audiodec" or "ErrorDialog" or "GnmDriver" or "Http" or "ImeDialog" or
        "JpegDec" or "JpegEnc" or "Keyboard" or "libkernel" or "MsgDialog" or "Net" or "NetCtl" or
        "NpCommon" or "NpManager" or "NpTrophy" or "PngDec" or "PngEnc" or "Rtc" or "SaveData" or
        "ScreenShot" or "Ssl" or "Sysmodule" or "Usbd" or "Zlib";

    public string Reason(JsonElement d)
    {
        string name = d.Str("name");
        if (d.Type().EndsWith("()", StringComparison.Ordinal)) return "C declaration has no parameter prototype";
        if (d.Flag("variadic")) return "variadic ABI";
        if (!Guest) return "outside reviewed public guest modules";
        if (!name.StartsWith("sce", StringComparison.Ordinal) || name != d.Str("mangledName")) return "not a direct sce C export";
        if (Name == "Keyboard" && name is not ("sceKeyboardInit" or "sceKeyboardOpen" or "sceKeyboardClose" or
            "sceKeyboardReadState" or "sceKeyboardGetKey2Char")) return "marked not reversed in Keyboard.h";
        if (name is "sceKernelHasNeoMode" or "sceKernelHwHasOpticalOut") return "marked guessed in libkernel.h";
        string conflict = Conflicts.Rejection(name, d.Type());
        if (conflict != "") return "shadPS4 v0.21.0 ABI conflict: " + conflict;
        if (name is "sceKernelDlsym" or "sceKernelLoadStartModule" or "sceKernelStopUnloadModule" or
            "sceKernelGetFsSandboxRandomWord" or "sceKernelGetOpenPsIdForSystem" or "sceKernelGetPageTableStats" or
            "sceKernelIccSetBuzzer" or "sceKernelSetFsstParam" or "sceKernelGetGPI" or "sceKernelGetAppInfo" or
            "sceKernelGetModuleInfo" or "sceKernelGetModuleList" or "sceKernelIsAuthenticNeo" or "sceKernelIsCEX" or
            "sceKernelIsDevKit" or "sceKernelIsGenuineN" or "sceKernelIsInSandbox" or "sceKernelIsKratos" or
            "sceKernelIsTestKit" or "sceSysmoduleLoadModuleInternal" or "sceSysmoduleUnloadModuleInternal" or
            "sceHttpsDisableOption" or "sceHttpsSetSslCallback")
            return "excluded system, dynamic loading or security-sensitive interface";
        return "";
    }
}

sealed class Generator(string root, string bin, string work)
{
    // OpenOrbis v0.5.4, toolchain-llvm-18.tar.gz. Only these files are exposed to Clang.
    const string LockedTree = "747971fe0123ccc97bc2a082458d0c514ae918adada7a183ac672438f6993b63";
    readonly ConcurrentBag<Row> rows = [];
    readonly ConcurrentBag<(Module Module, int Methods, int Types, int Fields)> stats = [];

    static int Main(string[] args)
    {
        CultureInfo.DefaultThreadCurrentCulture = CultureInfo.InvariantCulture;
        try
        {
            new Generator(args[0], args[1], args[2]).Run(int.Parse(args[3]));
            return 0;
        }
        catch (Exception error)
        {
            Console.Error.WriteLine(error);
            return 1;
        }
    }

    void CheckInputs()
    {
        using var digest = IncrementalHash.CreateHash(HashAlgorithmName.SHA256);
        var files = Directory.EnumerateFiles(Path.Join(root, "include"), "*", SearchOption.AllDirectories)
            .Concat(Directory.EnumerateFiles(Path.Join(root, "lib"), "*.so"))
            .Select(p => Path.GetRelativePath(root, p).Replace('\\', '/')).Order(StringComparer.Ordinal);
        foreach (string name in files)
        {
            digest.AppendData(Encoding.UTF8.GetBytes(name + "\n"));
            digest.AppendData(SHA256.HashData(File.ReadAllBytes(Path.Join(root, name))));
        }
        string tree = Convert.ToHexStringLower(digest.GetHashAndReset());
        if (tree != LockedTree) throw new InvalidDataException($"Unexpected OpenOrbis header/stub tree {tree}. Use the pinned v0.5.4 archive.");
        Console.WriteLine($"OpenOrbis v0.5.4 include + lib/*.so sha256={tree}");
    }

    void Run(int jobs)
    {
        CheckInputs();
        foreach (string sub in new[] { "emit", "checks", "native" }) Directory.CreateDirectory(Path.Join(work, sub));
        var modules = Directory.EnumerateFiles(Path.Join(root, "include", "orbis"), "*.h")
            .Select(h => new Module(Path.GetFileNameWithoutExtension(h))).Where(m => !m.Manual).ToArray();
        Parallel.ForEach(modules, new ParallelOptions { MaxDegreeOfParallelism = jobs }, module =>
        {
            try { Generate(module); }
            catch (Exception ex) { throw new InvalidDataException(module.Header + ": " + ex.Message, ex); }
        });

        var ordered = rows.OrderBy(r => r.Module, StringComparer.Ordinal).ThenBy(r => r.Symbol, StringComparer.Ordinal).ToArray();
        if (ordered.GroupBy(r => (r.Module, r.Symbol)).Any(g => g.Count() != 1))
            throw new InvalidDataException("duplicate module + symbol");
        if (ordered.Count(r => r.Reason == "") != stats.Sum(s => s.Methods))
            throw new InvalidDataException("coverage differs from emitted import count");
        Write("emit/coverage.csv", "module,header,symbol,reason\n" + string.Join('\n', ordered.Select(r => r.Csv)));
        var successes = stats.OrderBy(x => x.Module.Library, StringComparer.Ordinal).ToArray();
        var checks = new StringBuilder("using System;\nstatic partial class Verify\n{\n    static void Main()\n    {\n")
            .AppendLine("        if (IntPtr.Size != 8 || !BitConverter.IsLittleEndian) throw new PlatformNotSupportedException();");
        var report = new StringBuilder("module,header,imports,types,fields\n");
        foreach (var item in successes)
        {
            checks.AppendLine($"        Check{item.Module.Class}();");
            report.AppendLine($"{item.Module.Library},{item.Module.Header},{item.Methods},{item.Types},{item.Fields}");
        }
        var result = $"modules={stats.Count} imports={stats.Sum(x => x.Methods)} layouts={stats.Sum(x => x.Types)} fields={stats.Sum(x => x.Fields)}";
        checks.AppendLine($"        Console.WriteLine(\"PASS managed ABI {result}\");").AppendLine("    }").AppendLine("}");
        Write("checks/Main.cs", checks.ToString());
        Write("sources.txt", string.Join('\n', successes.Select(s => s.Module.Class + ".g.cs")));
        var inputs = new StringBuilder("<Project><ItemGroup>\n<Compile Include=\"$(BindingWork)/checks/Main.cs\" />\n");
        foreach (var item in successes)
            inputs.AppendLine($"<Compile Include=\"$(BindingWork)/emit/{item.Module.Class}.g.cs;$(BindingWork)/checks/{item.Module.Class}.cs\" />");
        Write("inputs.props", inputs.AppendLine("</ItemGroup></Project>").ToString());
        Write("abi.csv", report.ToString());
        Console.WriteLine($"PASS clang x86_64-ps4-elf ABI and exports {result} headers={modules.Length} rows={ordered.Length}");
        foreach (var g in ordered.Where(x => x.Reason != "").GroupBy(x => x.Reason).OrderByDescending(x => x.Count()))
            Console.WriteLine($"  {g.Count(),5}  {g.Key}");
    }

    public void Write(string name, string data)
    {
        File.WriteAllText(Path.Join(work, name), data.ReplaceLineEndings("\n").TrimEnd() + "\n", new UTF8Encoding(false));
    }

    (int Exit, string Out, string Err) RunTool(string tool, IEnumerable<string> args)
    {
        var psi = new ProcessStartInfo(Path.Join(bin, tool + ".exe")) {
            UseShellExecute = false, RedirectStandardOutput = true, RedirectStandardError = true,
            StandardOutputEncoding = Encoding.UTF8, StandardErrorEncoding = Encoding.UTF8, CreateNoWindow = true
        };
        foreach (string name in new[] { "CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH", "OBJC_INCLUDE_PATH" })
            psi.Environment.Remove(name);
        foreach (var arg in args) psi.ArgumentList.Add(arg);
        using var proc = Process.Start(psi) ?? throw new IOException(tool);
        var stdout = proc.StandardOutput.ReadToEndAsync();
        var stderr = proc.StandardError.ReadToEndAsync();
        proc.WaitForExit();
        return (proc.ExitCode, stdout.GetAwaiter().GetResult(), stderr.GetAwaiter().GetResult());
    }

    (int Exit, string Out, string Err) Clang(Module m, params string[] args)
    {
        string include = Path.Join(root, "include");
        var flags = new List<string> {
            "--target=x86_64-ps4-elf", "-xc", "-std=gnu11", "-fno-color-diagnostics", "-ferror-limit=0",
            "-nostdinc", "-isystem", include, "-idirafter", Path.Join(include, "orbis", "_types"),
            "-include", "stdint.h", "-include", "stddef.h", "-include", "stdbool.h"
        };
        if (m.Name == "libkernel") flags.AddRange(["-include", "sched.h"]);
        if (m.Name == "SysCore") flags.AddRange(["-include", "orbis/_types/kernel.h"]);
        return RunTool("clang", flags.Concat(args));
    }

    HashSet<string> Exports(Module m)
    {
        var stub = Path.Join(root, "lib", $"lib{m.Library}.so");
        if (!File.Exists(stub)) return [];
        var result = RunTool("llvm-nm", ["-D", "--defined-only", "-P", stub]);
        if (result.Exit != 0) throw new InvalidDataException(result.Err);
        return result.Out.Split('\n').Select(l => l.Split(' ', StringSplitOptions.RemoveEmptyEntries))
            .Where(parts => parts.Length >= 2 && parts[1] is "T" or "W").Select(parts => parts[0]).ToHashSet(StringComparer.Ordinal);
    }

    void Generate(Module m)
    {
        void Log(string name, string reason) => rows.Add(new(m.Library, m.Header, name, reason));
        string header = Path.Join(root, "include", m.Header);
        string include = $"<{m.Header}>";
        if (m.Name == "JpegEnc")
        {
            // One upstream declaration references an undefined type. Drop just that line.
            // Do not infer a spelling or let Clang error recovery invent its parameter type.
            string[] lines = File.ReadAllLines(header);
            int bad = Array.FindIndex(lines, x => x.Contains("sceJpegEncEncode(") && x.Contains("OrbisJpgEncOutputInfo"));
            if (bad < 0) throw new InvalidDataException("Unexpected JpegEnc header");
            lines[bad] = "";
            header = Path.Join(work, "native", "JpegEnc.filtered.h");
            include = "\"JpegEnc.filtered.h\"";
            Write("native/JpegEnc.filtered.h", string.Join('\n', lines));
            Log("sceJpegEncEncode", "undefined OrbisJpgEncOutputInfo in v0.5.4");
        }
        var ast = Clang(m, "-fsyntax-only", "-Xclang", "-ast-dump=json", header);
        if (ast.Exit != 0 && m.Guest) throw new InvalidDataException(ast.Err);
        if (ast.Err.Length != 0) Write($"native/{m.Class}.diagnostics.txt", ast.Err.Replace(root, "<toolchain>"));
        using var doc = JsonDocument.Parse(ast.Out);
        var decls = doc.RootElement.Inner().ToArray();
        var functions = decls.Where(d => d.Kind() == "FunctionDecl" && !d.Flag("isImplicit") &&
            !d.Child("loc").Has("includedFrom") && d.Str("storageClass") != "static")
            .GroupBy(d => d.Str("name"), StringComparer.Ordinal).OrderBy(g => g.Key, StringComparer.Ordinal).ToList();
        string failure = ast.Exit == 0 ? "" : m.Name switch {
            "Font" or "FontFt" => "missing orbis/_types/font.h in v0.5.4",
            _ => "not a valid public C11 header"
        };
        if (functions.Count == 0) Log("", failure == "" ? "no public C declarations" : failure);
        var available = m.Guest ? Exports(m) : [];
        var types = new Types(decls);
        var methods = new List<Method>();
        foreach (var group in functions)
        {
            string name = group.Key;
            var d = group.First();
            string reason = failure != "" ? failure : m.Reason(d);
            if (reason == "" && group.Any(x => x.Type() != d.Type())) reason = "inconsistent declarations";
            if (reason == "" && !available.Contains(name)) reason = $"not exported by lib{m.Library}.so";
            if (reason == "")
            {
                try { methods.Add(types.Method(d)); }
                catch (Unsupported e) { reason = e.Message; }
            }
            Log(name, reason);
        }
        if (methods.Count == 0) return;
        var emitter = new Output(m, methods);
        var file = $"native/{m.Class}.c";
        Write(file, emitter.Native(include));
        var result = Clang(m, "-S", "-emit-llvm", "-o", "-", Path.Join(work, file));
        if (result.Exit != 0) throw new InvalidDataException(result.Err);
        emitter.Layout(result.Out);
        if (emitter.NeedsBitLayout)
        {
            var dump = Clang(m, "-fsyntax-only", "-Xclang", "-fdump-record-layouts-complete", Path.Join(work, file));
            if (dump.Exit != 0) throw new InvalidDataException(dump.Err);
            emitter.BitLayout(dump.Out);
        }
        Write($"emit/{m.Class}.g.cs", emitter.Managed());
        Write($"checks/{m.Class}.cs", emitter.Tests());
        stats.Add((m, methods.Count, emitter.Count, emitter.Fields));
    }
}
