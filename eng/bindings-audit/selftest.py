"""Offline regression tests for audit.py. No binding method is called."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

from link_probe import inspect_probe, run, sha256

HERE = Path(__file__).resolve().parent
PROJECT = """<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup>
    <TargetFramework>net11.0</TargetFramework>
    <AllowUnsafeBlocks>true</AllowUnsafeBlocks>
    <EnableDefaultCompileItems>false</EnableDefaultCompileItems>
  </PropertyGroup>
  <ItemGroup><Compile Include="Fixture.cs" /></ItemGroup>
</Project>
"""
# The erroneous negative fixtures use known Pad.h and libkernel.h prototypes.
SOURCE = """using System.Runtime.InteropServices;
#if WRONG_PROFILE
namespace OpenOrbis.ShadPS4;
#else
namespace OpenOrbis;
#endif

public static unsafe partial class Pad
{
#if WRONG_FLAGS
    [DllImport("ScePad", EntryPoint="scePadInit", ExactSpelling=false, CallingConvention=CallingConvention.StdCall)]
    private static extern int Renamed();
#else
    [DllImport("ScePad", ExactSpelling=true, CallingConvention=CallingConvention.Cdecl)]
    public static extern int scePadInit();
#endif
#if WRONG_MODULE
    [DllImport("kernel", ExactSpelling=true, CallingConvention=CallingConvention.Cdecl)]
#else
    [DllImport("ScePad", ExactSpelling=true, CallingConvention=CallingConvention.Cdecl)]
#endif
    public static extern int scePadClose(int handle);
}

public static unsafe partial class Kernel
{
    [DllImport("kernel", ExactSpelling=true, CallingConvention=CallingConvention.Cdecl)]
    public static extern int sceKernelUsleep(uint usecs);
}
"""
COLS = "module,header,symbol,reason\n"
PAD = """ScePad,orbis/Pad.h,scePadInit,
ScePad,orbis/Pad.h,scePadClose,
ScePad,orbis/Pad.h,scePadConnectPort,"unknown prototype, skipped"
"""
KERNEL = """kernel,orbis/libkernel.h,sceKernelUsleep,
unresolved,orbis/unresolved.h,,no functions
"""


def require(condition, description):
    if not condition:
        raise RuntimeError(description)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--out", type=Path, required=True)
    p.add_argument("--toolchain", type=Path, default=os.environ.get("OO_PS4_TOOLCHAIN"))
    p.add_argument("--llvm-bin", type=Path)
    args = p.parse_args()
    if not args.toolchain:
        p.error("set OO_PS4_TOOLCHAIN or pass --toolchain")
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    source = out / "OpenOrbis.Bindings.csproj"
    source.write_text(PROJECT, encoding="utf-8")
    (out / "Fixture.cs").write_text(SOURCE, encoding="utf-8")
    offline = out / "offline"
    offline.mkdir(exist_ok=True)
    kernel = out / "kernel.csv"
    kernel.write_text(COLS + KERNEL, encoding="utf-8-sig")
    passed = []

    def case(name, define="", pad=PAD, expected=()):
        work = out / name
        work.mkdir(exist_ok=True)
        manifest = work / "pad.csv"
        manifest.write_text(COLS + pad, encoding="utf-8")
        run(["dotnet", "build", source, "-c", "Release", "-p:NuGetAudit=false",
             "-p:ImportDirectoryBuildProps=false", "-p:ImportDirectoryBuildTargets=false",
             "-p:BaseIntermediateOutputPath=" + (work / "obj").as_posix() + "/",
             "-p:DefineConstants=" + define, "--source", offline, "-o", work / "bin"], work / "build.log")
        cmd = [sys.executable, "-B", HERE / "audit.py", "--assembly", work / "bin/OpenOrbis.Bindings.dll",
               "--coverage", manifest, kernel, "--out", work / "audit"]
        package_map = work / "modules.json"
        modules = {"ScePad": {"symbols": ["scePadInit", "scePadClose"]},
                   "kernel": {"symbols": ["sceKernelUsleep"]}}
        for module, entry in modules.items():
            entry["sha256"] = sha256(args.toolchain / "lib" / f"lib{module}.so").upper()
        if name == "stale-map":
            modules["ScePad"]["symbols"].pop()
            modules["kernel"]["sha256"] = "0" * 64
        package_map.write_text(json.dumps(modules), encoding="utf-8")
        cmd += ["--toolchain", args.toolchain, "--modules", package_map]
        if args.llvm_bin:
            cmd += ["--llvm-bin", args.llvm_bin]
        result = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=150)
        (work / "audit.log").write_text(result.stdout + result.stderr, encoding="utf-8")
        report = json.loads((work / "audit/report.json").read_text(encoding="utf-8"))
        require(result.returncode == int(bool(expected)), f"{name}: {result.stderr}")
        require(report["passed"] == (not expected), f"{name}: wrong report status")
        require(report["totals"]["executed"] == 0, f"{name}: offline testing only")
        if not expected:
            require(report["moduleMap"]["verified"], "valid map rejected")
            require(report["totals"]["verified"] == 3 and report["totals"]["modulesLinked"] == 2,
                    f"{name}: expected three verified imports")
        for message in expected:
            require(any(message in error for error in report["errors"]), f"{name}: expected {message!r}")
        passed.append(name)

    case("valid")
    case("wrong-profile", "WRONG_PROFILE", expected=("public static class in OpenOrbis",))
    case("stale-map", expected=("symbol list differs", "library digest mismatch"))
    case("wrong-flags", "WRONG_FLAGS", expected=("ExactSpelling", "managed name", "public static extern"))
    bad = PAD.replace("scePadClose,", "scePadClose,skipped") + \
          "ScePad,orbis/Pad.h,scePadInit,\nScePad,orbis/Pad.h,scePadOpen,\n"
    case("manifest-mismatch", pad=bad, expected=("duplicate generated", "skipped by generator", "missing DLL"))
    wrong = PAD.replace("ScePad,orbis/Pad.h,scePadClose", "kernel,orbis/Pad.h,scePadClose")
    case("wrong-module", "WRONG_MODULE", wrong, ("missing dynamic function exports", "ld.lld"))
    original = (out / "valid/audit/modules/libScePad/imports.txt").read_text(encoding="utf-8")
    for name, text in [
        ("foreign-dependency", original.replace("[libScePad.so]", "[libc.so.6]")),
        ("dynamic-loader", original + "\n  INTERP 0\n"),
        ("lost-relocation", original.replace("R_X86_64_64", "R_X86_64_NONE", 1)),
        ("wrong-symbol-type", original.replace("FUNC", "OBJECT", 1)),
    ]:
        try:
            inspect_probe(text, ["scePadClose", "scePadInit"], "libScePad.so")
        except ValueError:
            passed.append(name)
        else:
            raise RuntimeError(f"{name}: corrupt probe was accepted")
    summary = {"passed": passed, "executedApis": 0}
    (out / "selftest.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(summary))


if __name__ == "__main__":
    main()
