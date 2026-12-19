"""Build the upstream workstation NativeAOT runtime directly for the Orbis sysroot."""
import argparse
import concurrent.futures
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
LOCK = json.loads((ROOT / "eng/versions.json").read_text())
p = argparse.ArgumentParser()
p.add_argument("--runtime", type=Path, required=True)
p.add_argument("--out", type=Path, default=ROOT / "artifacts/native")
p.add_argument("--toolchain", type=Path, default=os.getenv("OO_PS4_TOOLCHAIN"))
p.add_argument("--jobs", type=int, default=5)
p.add_argument("--only", help="regular expression for developer builds")
args = p.parse_args()
if not args.toolchain or not (args.toolchain / "link.x").exists():
    sys.exit("Set OO_PS4_TOOLCHAIN with eng/setup.ps1")
oo = args.toolchain.resolve()
out = args.out.resolve()
obj = out / "obj"
obj.mkdir(exist_ok=True, parents=True)
runtime = args.runtime.resolve()
if subprocess.check_output(["git", "-C", runtime, "rev-parse", "HEAD"], text=True).strip() != LOCK["runtime"]:
    sys.exit("runtime checkout does not match versions.json")
if subprocess.call(["git", "-C", runtime, "diff", "--quiet", "HEAD", "--", "src/coreclr", "src/native"]):
    sys.exit("Build from unmodified runtime sources")
cc = Path(shutil.which("clang") or "clang")
if LOCK["llvm"]["version"] not in subprocess.check_output([cc, "--version"], text=True):
    sys.exit("Use the pinned clang in eng/setup.ps1")
core = runtime / "src/coreclr"
rt = core / "nativeaot/Runtime"
shared = core / "runtime"
gc = core / "gc"
native = runtime / "src/native"
unwind = native / "external/llvm-libunwind"
port = ROOT / "native"

def save(path, data):
    if not path.exists() or path.read_text(encoding="utf-8") != data:
        path.write_text(data, encoding="utf-8", newline="\n")

def configure(path, enabled):
    config = re.sub(r"#cmakedefine01\s+(\w+)", lambda m: f"#define {m[1]} {int(m[1] in enabled)}",
                    path.read_text())
    save(obj / path.stem, config)

save(obj / "runtime_version.h", '#define RuntimeProductVersion 11.0.1-openorbis+' + LOCK["runtime"][:12] + '\n')
configure(rt / "unix/config.h.in", {"HAVE_GREGSET_T", "HAVE_UCONTEXT_H"})
configure(gc / "unix/config.gc.h.in", {"HAVE_SYS_TIME_H", "HAVE_SYS_MMAN_H"})
configure(native / "minipal/minipalconfig.h.in", set())

# Keep the source lists and unity order from the exact upstream revision.
cmake = (rt / "CMakeLists.txt").read_text()
def source_list(key):
    body = re.search(r"set\(" + key + r"\s+([^)]+)\)", cmake)[1]
    for line in body.split():
        name = line.replace("$"+"{GC_DIR}", gc.as_posix()).replace("$"+"{RUNTIME_DIR}", shared.as_posix())
        name = name.replace("$"+"{CLR_SRC_NATIVE_DIR}", native.as_posix())
        yield rt / name

save(obj / "workstation.cpp", "".join(f'#include "{f.as_posix()}"\n' for f in source_list("GC_WKS_SVR_SOURCES")))
sources = list(source_list("COMMON_RUNTIME_SOURCES"))
sources.extend(rt / n for n in (
    "unix/NativeContext.cpp", "AsmOffsetsVerify.cpp", "clrgc.disabled.cpp",
    "unix/UnwindHelpers.cpp", "unix/UnixNativeCodeManager.cpp",
    "../Bootstrap/main.cpp", "../Bootstrap/stdcppshim.cpp"))
sources.extend([obj / "workstation.cpp", shared / "SignalSafeThreadMap.cpp",
                gc / "vxsort/dummy.cpp", unwind / "src/libunwind.cpp", unwind / "src/UnwindRegistersRestore.S", unwind / "src/UnwindRegistersSave.S",
                unwind / "src/UnwindLevel1.c", unwind / "src/UnwindLevel1-gcc-ext.c"])
sources.extend(rt / "amd64" / (n+".S") for n in [
    "DispatchResolve", "ExceptionHandling", "GcProbe", "MiscStubs", "PInvoke", "InteropThunksHelpers",
    "UniversalTransition"])
sources.extend(shared / "amd64" / (n+".S") for n in ["AllocFast", "StubDispatch", "WriteBarriers"])
sources.extend(native / "minipal" / (n+".c") for n in ["cpufeatures", "cpuid", "utf8", "strings"])
sources.append(port / "orbis_thunks.S")
sources.extend(sorted(port.glob("*.cpp")))
sources.extend(sorted(port.glob("*.c")))
sources.extend(sorted(port.glob("system/*.c")))

defines = """
HOST_UNIX TARGET_UNIX TARGET_OPENORBIS HOST_AMD64 TARGET_AMD64 HOST_64BIT TARGET_64BIT
UNIX_AMD64_ABI FEATURE_NATIVEAOT NATIVEAOT _LIB NDEBUG _GNU_SOURCE
VERIFY_HEAP FEATURE_HIJACK FEATURE_CONSERVATIVE_GC FEATURE_USE_SOFTWARE_WRITE_WATCH_FOR_GC_HEAP
FEATURE_MANUALLY_MANAGED_CARD_BUNDLES
_LIBUNWIND_DISABLE_ZERO_COST_APIS=1 _LIBUNWIND_IS_NATIVE_ONLY _LIBUNWIND_IS_BAREMETAL
""".split()
includes = [obj, port, rt/"inc", rt, gc, gc/"env", shared, rt/"unix", rt/"amd64",
            core/"pal/inc/rt", native, native/"inc", unwind/"include"]
base = ["--target=x86_64-ps4-elf", "-march=x86-64-v2", "-fPIC", "-O2", "-ffunction-sections",
        "-fdata-sections", "-fno-strict-aliasing", "-fno-omit-frame-pointer", "-isysroot", str(oo)]
def flags(src):
    ext = src.suffix
    opts = list(base)
    if ext == ".cpp":
        opts += ["-std=c++17", "-include", str(port/"platform.h"), "-Wno-invalid-offsetof", "-fno-exceptions", "-fno-rtti", "-nostdinc++",
                 "-isystem", str(oo/"include/c++/v1")]
    if ext == ".c":
        opts += ["-std=c11"]
    if src.parent == obj/"cxxabi":
        opts.extend(["-I"+str(src.parent), "-I"+str(unwind/"src")])
    opts.extend(["-isystem", str(oo/"include")])
    if src.parent == port/"system":
        opts.extend(["-I"+str(i) for i in (port/"system", native/"libs/Common", native/"libs/System.Native")])
    opts.extend(["-D"+d for d in defines])
    opts.extend(["-I"+str(i) for i in includes])
    return opts

# .NET's libunwind records a register's saved location for the GC. The
# C++ Itanium ABI exposes only the new value. Its level-1 entry points
# must pass a null location to .NET's private four-argument setter.
# Scope the three-argument public declaration to these two sources.
cxxabi = obj/"cxxabi"
cxxabi.mkdir(exist_ok=True)
header = (unwind/"include/unwind_itanium.h").read_text()
pos = "uintptr_t new_value, uintptr_t *pos"
if header.count(pos) != 1:
    sys.exit("Unrecognized libunwind register setter.")
save(cxxabi/"unwind_itanium.h", header.replace(pos, "uintptr_t new_value"))
for source in (unwind/"src/UnwindLevel1.c", unwind/"src/UnwindLevel1-gcc-ext.c"):
    text, count = re.subn(r"^(  __unw_set_reg\(.+)\);$", r"\1, NULL);", source.read_text(), flags=re.M)
    if count != 2:
        sys.exit(f"Unexpected register calls in {source.name}")
    save(cxxabi/source.name, text)
    sources[sources.index(source)] = cxxabi/source.name

def overlay(name, changes):
    """Patch generated copies. Refuse to silently lose an adaptation on an upstream change."""
    source = next(s for s in sources if s.name == name)
    text = source.read_text()
    for old, new in changes:
        if text.count(old) != 1:
            sys.exit(f"Expected exactly one patch site for {old!r} in {name}")
        text = text.replace(old, new)
    dest = obj/name
    save(dest, text)
    sources[sources.index(source)] = dest

overlay("UnixNativeCodeManager.cpp", [
    ("    ETW::LoaderLog::ModuleLoad(pModule);",
     "#ifdef FEATURE_EVENT_TRACE\n    ETW::LoaderLog::ModuleLoad(pModule);\n#endif")])
overlay("startup.cpp", [
    ("int cpuFeatures = minipal_getcpufeatures();",
     "int cpuFeatures = minipal_getcpufeatures() & IntrinsicConstants_Invalid;")])
# Keep Thread's ABI (including unwind offsets) and use cooperative GC polls on this platform.
overlay("threadstore.cpp", [
    ("#ifdef FEATURE_HIJACK\n                if (!observeOnly)",
     "#if defined(FEATURE_HIJACK) && !defined(TARGET_OPENORBIS)\n                if (!observeOnly)")])
# The finalizer normally starts asynchronously. Ensure it has installed TLS and
# attached to the thread store before a short program can exit. At this point
# GC initialization has not begun, so the manual completion event is unused.
overlay("FinalizerHelpers.cpp", [
    ("    g_pFinalizerThread = PTR_Thread(pThread);",
     "    g_pFinalizerThread = PTR_Thread(pThread);\n    g_FinalizerDoneEvent.Set();"),
    ("if (!PalStartFinalizerThread(FinalizerStart, (void*)g_FinalizerEvent.GetOSEvent()))\n        return false;",
     "if (!PalStartFinalizerThread(FinalizerStart, (void*)g_FinalizerEvent.GetOSEvent()))\n"
     "        return false;\n"
     "    if (g_FinalizerDoneEvent.Wait(INFINITE, false) != WAIT_OBJECT_0) return false;\n"
     "    g_FinalizerDoneEvent.Reset();")])
overlay("main.cpp", [
    ("#ifndef NATIVEAOT_DLL\n\n#if defined(_WIN32)\nint __cdecl wmain",
     '#ifndef NATIVEAOT_DLL\nextern "C" void OrbisConfigureLaunch(int, char **);\n\n#if defined(_WIN32)\nint __cdecl wmain'),
    ("    int initval = InitializeRuntime();",
     "    OrbisConfigureLaunch(argc, argv);\n    int initval = InitializeRuntime();"),
    ("    minipal_increase_descriptor_limit();",
     "    // Orbis has a fixed descriptor limit.")])

asm = rt/"unix/AsmOffsets.cpp"
save(obj/"AsmOffsets.inc", subprocess.check_output([cc, *flags(rt/"amd64/AllocFast.S"), "-x", "c++", "-E", "-P", asm], text=True))
inputs = hashlib.sha256(Path(__file__).read_bytes())
for header in sorted(port.rglob("*.h")):
    inputs.update(header.relative_to(port).as_posix().encode())
    inputs.update(header.read_bytes())
inputs.update((ROOT / "eng/bindings/shadps4/SaveData.h").read_bytes())
inputs.update(LOCK["openorbis"]["sha256"].encode())
inputs.update(LOCK["runtime"].encode())
inputs.update((obj/"AsmOffsets.inc").read_bytes())

def build(src):
    dest = obj / (src.name+".o")
    stamp = obj / (src.name+".stamp")
    log = obj / (src.name+".log")
    cmd = [str(cc), *flags(src), "-c", str(src), "-o", str(dest)]
    digest = hashlib.sha256(inputs.digest() + json.dumps(cmd).encode() + src.read_bytes()).hexdigest()
    if dest.exists() and stamp.exists() and stamp.read_text() == digest:
        return dest
    res = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    save(log, res.stdout)
    if res.returncode:
        errors = [s for s in res.stdout.splitlines() if "error:" in s]
        print(src.name, errors[0] if errors else res.stdout[-250:], flush=True)
        return None
    stamp.write_text(digest)
    return dest

if args.only:
    sources = [s for s in sources if re.search(args.only, s.name)]
with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
    objects = list(pool.map(build, sources))
print(f"Built {len(objects)-objects.count(None)} / {len(objects)} objects.")
if None in objects:
    sys.exit(1)
if not args.only:
    archive = out / "libNativeAOT.OpenOrbis.a"
    archive.unlink(missing_ok=True)
    subprocess.run(["llvm-ar", "rcs", archive, *objects], check=True)
