"""Validate OpenOrbis link-time imports. Never load or execute a stub library."""
from __future__ import annotations

import hashlib
import os
from pathlib import Path
import re
import subprocess

IDENTIFIER = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(command, log: Path | None = None, cwd: Path | None = None) -> str:
    proc = subprocess.run(command, cwd=cwd, capture_output=True, encoding="utf-8",
                          errors="replace", timeout=120, env={**os.environ, "LC_ALL": "C"})
    if log:
        log.write_text(proc.stdout + proc.stderr, encoding="utf-8")
    if proc.returncode:
        detail = (proc.stderr or proc.stdout).strip()[:1600]
        raise ValueError(f"{Path(command[0]).name} exited {proc.returncode}: {detail}")
    return proc.stdout


def dynamic_symbols(text: str):
    # LLVM 18 llvm-readelf --wide --dyn-syms. Ignore .symtab entirely.
    for line in text.splitlines():
        fields = line.split()
        if len(fields) >= 8 and fields[0].endswith(":") and fields[0][:-1].isdigit():
            yield fields[7], fields[3], fields[4], fields[5], fields[6]


def read_elf(tools, path, log):
    text = run([tools["llvm-readelf"], "-W", "-h", "-l", "-d", "--dyn-syms", "-r", path], log)
    required = (r"Class:\s+ELF64\b", r"Data:.*little endian", r"Type:\s+DYN\b",
                r"Machine:.*X86-64", r"Symbol table '.dynsym' contains")
    if not all(re.search(pattern, text) for pattern in required):
        raise ValueError(f"{path.name} is not a dynamic x64 little-endian ELF with .dynsym")
    return text


def inspect_probe(text: str, expected: list[str], library: str) -> dict:
    needed = re.findall(r"\(NEEDED\).*?\[([^\]]+)\]", text)
    if needed != [library]:
        raise ValueError(f"expected DT_NEEDED [{library}], found {needed}")
    if re.search(r"^\s*INTERP\b|\((?:RPATH|RUNPATH|TEXTREL)\)", text, re.MULTILINE):
        raise ValueError("unexpected interpreter, library search path or text relocations")
    imports = [(name, kind, binding, visibility) for name, kind, binding, visibility, section
               in dynamic_symbols(text) if section == "UND"]
    if sorted(imports) != [(name, "FUNC", "GLOBAL", "DEFAULT") for name in expected]:
        raise ValueError("undefined ELF function symbols do not exactly match the address table")
    # Every function must contribute exactly one live, contiguous eight-byte
    # dynamic address slot. This also rules out eliminated or aliased references.
    relocs = re.findall(r"^([0-9a-fA-F]+)\s+[0-9a-fA-F]+\s+R_X86_64_64\s+"
                        r"0+\s+(\S+)\s+\+\s+0\s*$", text, re.MULTILINE)
    offsets = [int(offset, 16) for offset, _ in relocs]
    if ([name for _, name in relocs] != expected or not offsets or offsets[0] % 8 or
            offsets != [offsets[0] + 8 * index for index in range(len(offsets))] or
            text.count("R_X86_64_") != len(expected)):
        raise ValueError("expected one R_X86_64_64 relocation per imported function")
    return {"needed": needed, "interpreter": None, "firstSlot": hex(offsets[0]),
            "functionImports": len(imports), "addressRelocations": len(offsets)}


def verify(module, names, toolchain, tools, out):
    names = sorted(names)
    details = {"module": module, "status": "not-requested", "exports": [], "errors": []}
    if not names:
        return details
    details["status"] = "failed"
    if not IDENTIFIER.fullmatch(module) or not all(IDENTIFIER.fullmatch(name) for name in names):
        details["errors"].append("invalid module or symbol identifier")
        return details

    library = f"lib{module}.so"
    source = toolchain / "lib" / library
    details["library"] = library
    # Use exact casing even on case-insensitive Windows filesystems.
    if not source.is_file() or source.resolve().name != library:
        details["errors"].append(f"missing exact library {library}")
        return details
    work = out / "modules" / f"lib{module}"
    work.mkdir(parents=True, exist_ok=True)
    details["artifacts"] = work.relative_to(out).as_posix()

    try:
        details["librarySha256"] = sha256(source)
        raw = read_elf(tools, source, work / "exports.txt")
        exported = {name for name, kind, binding, visibility, section in dynamic_symbols(raw)
                    if kind == "FUNC" and binding in {"GLOBAL", "WEAK"} and
                    visibility in {"DEFAULT", "PROTECTED"} and section not in {"UND", "ABS"}}
        details["exports"] = [name for name in names if name in exported]
        missing = sorted(set(names) - exported)
        if missing:
            details["errors"].append("missing dynamic function exports: " + ", ".join(missing))

        # No code, CRT, type declarations, or signatures. Each module gets a
        # separate PIE, so a matching name in a different DSO cannot hide a gap.
        asm = ['.section .data.rel.ro,"aw",@progbits', ".p2align 3"]
        asm.extend(f".quad {name}" for name in names)
        asm.append('.section .note.GNU-stack,"",@progbits')
        (work / "imports.s").write_text("\n".join(asm) + "\n", encoding="ascii")
        run([tools["clang"], "--target=x86_64-ps4-elf", "-x", "assembler", "-fPIC",
             "-c", "imports.s", "-o", "imports.o"], work / "assemble.log", work)
        run([tools["ld.lld"], "-m", "elf_x86_64", "-pie", "--no-dynamic-linker", "-e", "0",
             "--script", toolchain / "link.x", "-z", "defs", "--no-undefined", "--fatal-warnings",
             "--no-allow-shlib-undefined", "--as-needed", "-L", source.parent,
             "-o", "imports.elf", "imports.o", "-l:" + library], work / "link.log", work)
        elf = work / "imports.elf"
        details["elfSha256"] = sha256(elf)
        details.update(inspect_probe(read_elf(tools, elf, work / "imports.txt"), names, library))
        if not details["errors"]:
            details["status"] = "verified"
    except (OSError, ValueError, subprocess.TimeoutExpired) as error:
        details["errors"].append(str(error))
    return details
