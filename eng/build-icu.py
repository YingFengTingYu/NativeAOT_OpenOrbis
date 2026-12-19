"""Build the optional static ICU globalization payload from pinned public sources."""
import argparse
import concurrent.futures
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
pins = json.loads((root / "eng/versions.json").read_text())
p = argparse.ArgumentParser()
p.add_argument("--runtime", type=Path, required=True)
p.add_argument("--out", type=Path, required=True)
p.add_argument("--toolchain", type=Path, default=os.getenv("OO_PS4_TOOLCHAIN"))
p.add_argument("--jobs", type=int, default=3)
args = p.parse_args()
oo = args.toolchain.resolve()
rt = args.runtime.resolve()
out = args.out.resolve()
obj = out / "obj"
obj.mkdir(exist_ok=True, parents=True)
pin = pins["icu"]
tar = out / "icu.tgz"
if subprocess.check_output(["git", "-C", rt, "rev-parse", "HEAD"], text=True).strip() != pins["runtime"]:
    sys.exit("Use the pinned runtime for the ICU shim.")
if subprocess.call(["git", "-C", rt, "diff", "--quiet", "HEAD", "--", "src/native"]):
    sys.exit("Build the ICU shim from unmodified runtime sources.")
if pins["llvm"]["version"] not in subprocess.check_output(["clang", "--version"], text=True):
    sys.exit("Use the pinned llvm-mingw from eng/setup.ps1.")
if not tar.is_file():
    part = tar.with_suffix(".part")
    subprocess.run(["curl.exe", "-fLsS", "--retry", "4", "-o", part, pin["url"]], check=True)
    part.replace(tar)
if hashlib.sha256(tar.read_bytes()).hexdigest() != pin["sha256"]:
    sys.exit("Unexpected ICU source archive digest.")
subprocess.run(["tar.exe", "-xf", tar, "-C", out, "icu/source/common", "icu/source/i18n",
                "icu/source/data/in", "icu/LICENSE"], check=True)
src = out / "icu/source"
native = rt / "src/native"
shim = native / "libs/System.Globalization.Native"
data = src / "data/in/icudt78l.dat"
shutil.copyfile(src.parent / "LICENSE", out / "LICENSE-ICU.txt")
(obj / "config.h").write_text("#pragma once\n#define HAVE_UDAT_STANDALONE_SHORTER_WEEKDAYS 1\n#define HAVE_UCOL_CLONE 1\n")
# ICU can use this aligned, read-only symbol without reading external files.
(obj / "icudata.S").write_text('.section .rodata.icudata,"a",@progbits\n.p2align 6\n'
                               '.globl icudt78_dat\n.type icudt78_dat,@object\nicudt78_dat:\n'
                               f'.incbin "{data.as_posix()}"\n.size icudt78_dat, .-icudt78_dat\n')
flags = ["--target=x86_64-ps4-elf", "-march=x86-64-v2", "-O2", "-fPIC", "-ffunction-sections",
         "-fdata-sections", "-isysroot", str(oo), "-isystem", str(oo/"include"),
         "-D_GNU_SOURCE", "-DNDEBUG", "-DU_STATIC_IMPLEMENTATION", "-DUCONFIG_NO_FILE_IO=1",
         # Select BSD explicitly: the Orbis sysroot provides endian.h rather
         # than the optional FreeBSD sys/endian.h probed by upstream ICU.
         "-DU_CHARSET_IS_UTF8=1", "-DU_PLATFORM=U_PF_BSD", "-I"+str(src/"common"), "-I"+str(src/"i18n")]
inputs = hashlib.sha256(Path(__file__).read_bytes() + json.dumps(pins, sort_keys=True).encode()).digest()
sources = [obj/"icudata.S"]
sources += [shim / ("pal_" + name + ".c") for name in
            "calendarData casing collation common icushim_static idna locale localeNumberData localeStringData normalization timeZoneInfo".split()]
for module in ("common", "i18n"):
    paths = (src/module/"sources.txt").read_text().splitlines()
    sources.extend(src/module/name for name in paths if name.endswith((".c", ".cpp")))

def compile_source(path):
    module = path.parent.name
    name = f"icu-{module}-{path.name}"
    output = obj / (name+".o")
    stamp = obj / (name+".stamp")
    log = obj / (name+".log")
    cmd = ["clang", *flags]
    if path.suffix == ".cpp":
        cmd = ["clang++", "-nostdinc++", "-isystem", str(oo/"include/c++/v1"), *flags,
               "-std=c++20", "-fno-exceptions"]
    if path.parent == shim:
        cmd.extend(["-std=c11", "-DTARGET_UNIX", "-DLOCAL_BUILD", "-DSTATIC_ICU",
                    "-I"+str(obj), "-I"+str(native), "-I"+str(native/"libs/Common")])
    elif module in ("common", "i18n"):
        cmd.append("-DU_COMMON_IMPLEMENTATION" if module == "common" else "-DU_I18N_IMPLEMENTATION")
    cmd.extend(["-c", str(path), "-o", str(output)])
    sha = hashlib.sha256(inputs + json.dumps(cmd).encode() + path.read_bytes()).hexdigest()
    if output.exists() and stamp.exists() and stamp.read_text() == sha:
        return output
    r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if r.stdout:
        log.write_bytes(r.stdout)
    elif log.exists():
        log.unlink()
    if r.returncode:
        error = next((s for s in r.stdout.decode(errors="replace").splitlines() if "error:" in s), "failed")
        print(path.name, error, flush=True)
        return None
    stamp.write_text(sha)
    return output

with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
    objects = list(pool.map(compile_source, sources))
print(f"ICU: built {len(objects) - objects.count(None)} / {len(objects)} objects.")
if None in objects:
    sys.exit(1)
archive = out / "libGlobalization.OpenOrbis.a"
archive.unlink(missing_ok=True)
# Use a response file to avoid the Windows command line length limit.
rsp = obj / "icu.rsp"
rsp.write_text("".join(f'"{path.as_posix()}"\n' for path in objects), encoding="utf-8")
subprocess.run(["llvm-ar", "rcs", archive, "@"+str(rsp)], check=True)
