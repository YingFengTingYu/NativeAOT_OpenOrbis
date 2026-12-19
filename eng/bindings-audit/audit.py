"""Audit a net11.0 OpenOrbis.Bindings DLL against one or more generator manifests."""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor
import csv
import json
import os
import re
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import sys

from link_probe import IDENTIFIER, run, sha256, verify

HERE = Path(__file__).resolve().parent
NATIVE_PROFILE = "OpenOrbis-v0.5.4"
EMULATOR_PROFILE = "shadPS4-v.0.21.0"


def read_imports(assembly: Path, out: Path) -> dict:
    work = out / "metadata"
    work.mkdir(exist_ok=True)
    empty = work / "offline"
    empty.mkdir(exist_ok=True)
    run(["dotnet", "build", HERE / "ReadImports.csproj", "-c", "Release",
         "-p:ImportDirectoryBuildProps=false", "-p:ImportDirectoryBuildTargets=false",
         "-p:ImportDirectoryPackagesProps=false", "-p:NuGetAudit=false",
         "-p:BaseIntermediateOutputPath=" + (work / "obj").as_posix() + "/",
         "--source", empty, "-o", work / "bin"], work / "build.log")
    return json.loads(run(["dotnet", work / "bin/ReadImports.dll", assembly]))


def tools_for(args, report):
    tc = args.toolchain.resolve()
    if not (tc / "lib").is_dir() or not (tc / "link.x").is_file():
        raise ValueError(f"not an OpenOrbis toolchain: {tc}")
    report["linkScriptSha256"] = sha256(tc / "link.x")
    tools = {}
    versions = {"dotnet": run(["dotnet", "--version"]).strip()}
    if not versions["dotnet"].startswith("11."):
        raise ValueError("the metadata reader requires .NET SDK 11")
    lock_path = HERE.parent / "versions.json"
    pinned = "18.1.8"
    if lock_path.is_file():
        lock = json.loads(lock_path.read_text(encoding="utf-8-sig"))
        pinned = lock["llvm"]["version"]
        report["versionsSha256"] = sha256(lock_path)
    for name in ("clang", "ld.lld", "llvm-readelf"):
        exe = shutil.which(name, path=str(args.llvm_bin.resolve()) if args.llvm_bin else None)
        if not exe:
            raise ValueError(f"missing {name}, pass --llvm-bin")
        tools[name] = Path(exe).resolve()
        version = run([tools[name], "--version"])
        match = re.search(r"^.*\b" + re.escape(pinned) + r"\b.*$", version, re.MULTILINE)
        if not match:
            raise ValueError(f"expected LLVM {pinned} for {name}, received {version[:150]}")
        versions[name] = match[0].strip()
    report["tools"] = versions
    return tc, tools


def audit(args, report):
    out, issues = args.out, report["errors"]
    tc, tools = tools_for(args, report)
    metadata = read_imports(args.assembly, out)
    imports = metadata.pop("imports")
    metadata["sha256"] = sha256(args.assembly)
    report.update(assembly=metadata, imports=imports)
    if metadata["name"] != "OpenOrbis.Bindings" or not metadata["ilOnly"]:
        issues.append("expected an IL-only OpenOrbis.Bindings assembly")
    if metadata["targetFramework"] != ".NETCoreApp,Version=v11.0":
        issues.append("expected net11.0 TargetFrameworkAttribute")
    if not imports:
        issues.append("no P/Invoke methods in the assembly")

    review = json.loads((HERE.parent / "bindings/shadps4/review.json").read_text(encoding="utf-8"))
    emulator = json.loads((HERE.parent / "shadps4.lock.json").read_text(encoding="utf-8-sig"))
    if emulator["commit"] != review["commit"] or EMULATOR_PROFILE != "shadPS4-" + emulator["version"]:
        raise ValueError("Recheck the emulator ABI against the locked shadPS4 revision")
    supplements = {(("kernel" if name == "libkernel" else "Sce" + name), symbol): name
                   for name, symbols in review["modules"].items() for symbol in symbols}
    report["shadPS4"] = {"commit": review["commit"], "profile": EMULATOR_PROFILE}
    expected = {}
    skipped = set()
    duplicates = set()
    bad_headers = set()
    counts = defaultdict(Counter)
    names = defaultdict(set)
    header_set = set()
    for index, path in enumerate(args.coverage, 1):
        source = f"{index}:{path.name}"
        manifest = {"id": source, "sha256": sha256(path), "rows": 0}
        report["manifests"].append(manifest)
        with path.open(encoding="utf-8-sig", newline="") as stream:
            rows = csv.DictReader(stream, strict=True)
            columns = {"module", "header", "symbol", "reason"}
            if not rows.fieldnames or not columns.issubset(rows.fieldnames) or len(set(rows.fieldnames)) != len(rows.fieldnames):
                raise ValueError(f"{source}: expected module,header,symbol,reason columns")
            for row in rows:
                manifest["rows"] += 1
                where = f"{source}:{rows.line_num}"
                if None in row or any(row[k] is None for k in columns):
                    raise ValueError(f"{where}: malformed CSV row")
                module, symbol = row["module"], row["symbol"]
                item = (module, symbol)
                counts[module]["rows"] += 1
                if row["reason"].strip():
                    counts[module]["skipped"] += 1
                    if symbol:
                        skipped.add(item)
                    continue
                counts[module]["generated"] += 1
                if not IDENTIFIER.fullmatch(module) or not IDENTIFIER.fullmatch(symbol):
                    issues.append(f"{where}: invalid generated module or symbol")
                    continue
                if item in expected:
                    duplicates.add(item)
                    issues.append(f"{where}: duplicate generated import {module}!{symbol}")
                header = row["header"].replace("\\", "/")
                header_set.add(header)
                expected[item] = {"source": source, "line": rows.line_num, "header": header}
                profile = row.get("profile", NATIVE_PROFILE)
                rejection = row.get("headerRejection", "")
                if item in supplements:
                    if (profile != EMULATOR_PROFILE or not rejection or
                            header != f"orbis/{supplements[item]}.h"):
                        issues.append(f"{where}: invalid or missing shadPS4 provenance for {symbol}")
                    expected[item].update(profile=profile, headerRejection=rejection)
                elif profile != NATIVE_PROFILE or rejection:
                    issues.append(f"{where}: unreviewed ABI profile for {symbol}")
        if not manifest["rows"]:
            issues.append(f"{source}: empty manifest")
    if not expected:
        issues.append("no generated rows in the manifests")

    for header in sorted(header_set):
        parts = PurePosixPath(header)
        if (not header or parts.is_absolute() or ".." in parts.parts or ":" in header or
                not (tc / "include" / header).is_file()):
            bad_headers.add(header)
            issues.append(f"missing or invalid source header {header!r}")
    for module, symbol in sorted(skipped.intersection(expected)):
        issues.append(f"{module}!{symbol} is marked both skipped and generated")

    occurrences = Counter((m["module"], m["symbol"]) for m in imports)
    report["missingImports"] = []
    for module, symbol in sorted(expected.keys() - occurrences.keys()):
        report["missingImports"].append({"module": module, "symbol": symbol, **expected[module, symbol]})
        issues.append(f"missing DLL import {module}!{symbol}")
    for method in imports:
        module, symbol = method["module"], method["symbol"]
        item = module, symbol
        counts[module]["imports"] += 1
        method["coverage"] = expected.get(item)
        method["executed"] = False
        problems = []
        if item not in expected:
            problems.append("skipped by generator" if item in skipped else "not in manifest")
        elif item in duplicates or item in skipped or expected[item]["header"] in bad_headers:
            problems.append("conflicting or invalid manifest entry")
        if occurrences[item] != 1:
            problems.append("duplicate DLL import")
        namespace = "OpenOrbis.ShadPS4" if item in supplements else "OpenOrbis"
        if method["namespace"] != namespace or not method["publicStaticClass"]:
            problems.append("expected a public static class in " + namespace)
        if item in supplements and method["class"] != ("Kernel" if module == "kernel" else supplements[item]):
            problems.append("unexpected shadPS4 class")
        if not method["publicStaticMethod"] or not method["external"]:
            problems.append("expected a public static extern P/Invoke")
        if method["method"] != symbol:
            problems.append("managed name must match C entry point")
        if not method["exactSpelling"] or method["callingConvention"] != "Cdecl":
            problems.append("expected ExactSpelling=true and Cdecl")
        if not IDENTIFIER.fullmatch(module) or not IDENTIFIER.fullmatch(symbol):
            problems.append("invalid module or symbol")
        else:
            names[module].add(symbol)
        if problems:
            issues.append(f"{method['token']} {module}!{symbol}: " + ", ".join(problems))
        method["metadataVerified"] = not problems

    providers = defaultdict(list)
    for module in sorted(names):
        for name in sorted(names[module]):
            providers[name].append(module)
    report["crossModuleSymbols"] = {k: v for k, v in providers.items() if len(v) > 1}

    def check(module):
        return verify(module, names.get(module, set()), tc, tools, out)

    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        details = {record["module"]: record for record in pool.map(check, sorted(counts))}
    exported = {}
    for module, record in details.items():
        exported[module] = set(record.pop("exports"))
        record["executed"] = False
        for problem in record["errors"]:
            issues.append(f"{module}: {problem}")
    for method in imports:
        module = method["module"]
        method["exported"] = method["symbol"] in exported[module]
        method["linkVerified"] = method["exported"] and details[module]["status"] == "verified"
        method["verified"] = method["metadataVerified"] and method["linkVerified"]
        counts[module]["exported"] += int(method["exported"])
        counts[module]["verified"] += int(method["verified"])
    totals = Counter()
    for module, record in details.items():
        for key in ("rows", "generated", "skipped", "imports", "exported", "verified"):
            record[key] = counts[module][key]
            totals[key] += record[key]
    totals["modulesWithImports"] = sum(x["imports"] > 0 for x in details.values())
    totals["modulesLinked"] = sum(x["status"] == "verified" for x in details.values())
    totals["emulatorOnly"] = sum((m["module"], m["symbol"]) in supplements for m in imports)
    totals["executed"] = 0
    report["modules"] = list(details.values())
    report["totals"] = dict(totals)


def audit_map(path, report):
    # The SDK consumes this map for direct P/Invoke and native library selection.
    # Check exactly what will ship, independently of the generator manifest.
    result = {"sha256": sha256(path), "verified": False, "errors": []}
    report["moduleMap"] = result

    def reject_duplicate_keys(pairs):
        obj = {}
        for key, value in pairs:
            if key in obj:
                raise ValueError(f"duplicate key in module map: {key}")
            obj[key] = value
        return obj

    data = json.loads(path.read_text(encoding="utf-8-sig"), object_pairs_hook=reject_duplicate_keys)
    if not isinstance(data, dict):
        raise ValueError("expected a JSON object mapping modules to symbols")
    actual = defaultdict(list)
    for method in report["imports"]:
        actual[method["module"]].append(method["symbol"])
    digests = {item["module"]: item.get("librarySha256") for item in report["modules"]}
    errors = result["errors"]
    if report["crossModuleSymbols"]:
        errors.append("ambiguous direct imports in multiple libraries")
    for module in sorted(set(actual) | set(data)):
        entry = data.get(module)
        if module not in actual:
            errors.append(f"unused module {module}")
        elif not isinstance(entry, dict):
            errors.append(f"{module}: missing module or invalid record")
        else:
            symbols = entry.get("symbols")
            if (not isinstance(symbols, list) or not all(isinstance(s, str) for s in symbols) or
                    sorted(symbols) != sorted(actual[module])):
                errors.append(f"{module}: symbol list differs from DLL imports")
            if str(entry.get("sha256", "")).lower() != digests[module]:
                errors.append(f"{module}: library digest mismatch")
    result["verified"] = not errors
    report["errors"].extend(f"module map: {error}" for error in errors)


def markdown(report):
    lines = ["# OpenOrbis binding checks", "",
             "The audit reads .NET metadata and links one PS4 x64 ELF address table per module. "
             "It does not call the APIs or validate signatures, struct layouts, emulator behavior or hardware.", ""]
    if "moduleMap" in report:
        status = "verified" if report["moduleMap"]["verified"] else "failed"
        lines += [f"SDK module map and library SHA-256 checks {status}.", ""]
    if not report["passed"]:
        lines += [f"**Failed with {len(report['errors'])} errors.** See report.json.", ""]
    if not report.get("totals"):
        return "\n".join(lines)
    t = report["totals"]
    lines += [f"Verified {t['verified']} of {t['imports']} imports across {t['modulesLinked']} linked modules. "
              f"The manifests contain {t['generated']} generated rows and {t['skipped']} skipped rows. "
              "Modules with only skipped rows appear in report.json.", "",
              f"{t['emulatorOnly']} imports use separately reviewed shadPS4 ABI declarations. "
              "See the profile and headerRejection columns in coverage.csv.", "",
              "| Module | Generated | Skipped | DLL imports | Exports found | ELF link | Verified imports | Executed |",
              "|---|---:|---:|---:|---:|---|---:|---:|"]
    for row in report["modules"]:
        if row["imports"] or row["generated"]:
            lines.append("| {module} | {generated} | {skipped} | {imports} | {exported} | {status} | {verified} | 0 |".format(**row))
    return "\n".join(lines) + "\n"


def write_mapping(report, out):
    with (out / "imports.csv").open("w", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream, lineterminator="\n")
        writer.writerow(("module", "header", "symbol", "managed", "metadataVerified", "exported",
                         "linkVerified", "verified", "executed"))
        for method in report.get("imports", []):
            managed = ".".join(method[k] for k in ("namespace", "class", "method"))
            writer.writerow((method["module"], (method.get("coverage") or {}).get("header", ""),
                             method["symbol"], managed, method.get("metadataVerified", False),
                             method.get("exported", False), method.get("linkVerified", False),
                             method.get("verified", False), False))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--assembly", type=Path, required=True)
    parser.add_argument("--coverage", type=Path, nargs="+", action="extend", required=True)
    parser.add_argument("--modules", type=Path, help="optional SDK modules.json to verify against the DLL and libraries")
    parser.add_argument("--toolchain", type=Path, default=os.environ.get("OO_PS4_TOOLCHAIN"))
    parser.add_argument("--llvm-bin", type=Path, help="directory containing pinned clang, ld.lld and llvm-readelf")
    parser.add_argument("--jobs", type=int, default=2, choices=range(1, 17))
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    args.out = args.out.resolve()
    args.out.mkdir(parents=True, exist_ok=True)
    report = {"schemaVersion": 1, "passed": False, "errors": [], "manifests": [],
              "scope": {"metadata": True, "linkOnly": True, "signaturesChecked": False,
                        "emulator": "not-run", "hardware": "not-run"}}
    try:
        if args.toolchain is None:
            raise ValueError("set OO_PS4_TOOLCHAIN or pass --toolchain")
        audit(args, report)
        if args.modules:
            audit_map(args.modules, report)
        report["passed"] = not report["errors"]
    except (OSError, ValueError, csv.Error, subprocess.TimeoutExpired) as error:
        report["errors"].append(str(error))
    (args.out / "report.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    write_mapping(report, args.out)
    (args.out / "coverage.md").write_text(markdown(report), encoding="utf-8")
    print(json.dumps({"passed": report["passed"], "totals": report.get("totals"),
                      "errors": len(report["errors"]), "report": str(args.out / "report.json")}))
    for issue in report["errors"][:10]:
        print(issue, file=sys.stderr)
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
