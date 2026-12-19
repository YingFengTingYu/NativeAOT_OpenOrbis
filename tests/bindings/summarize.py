"""Join static verification with calls on successful, explicitly checked probe paths."""
import argparse
import csv
import hashlib
import io
import json
import zipfile
from collections import Counter
from pathlib import Path


def require(test, description):
    if not test:
        raise ValueError(description)


def rows(path):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        return list(csv.DictReader(stream))


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def key(row):
    return row["module"], row["symbol"]


def run(path, commit, managed):
    result = read(path / "result.json")
    log = (path / "guest.log").read_text(encoding="utf-8")
    require(result["passed"] and result["guestExitCode"] == 0 and not result["timedOut"] and
            not result["unexpectedCritical"] and result["commit"] == commit and result["expectedMarkers"] and
            all(marker in log for marker in result["expectedMarkers"]), f"unverified guest output in {path}")
    if managed:
        package = read(path / "package.json")
        audit = (path / "audit.log").read_text(encoding="utf-8")
        require(result["packageSha256"] == package["pkgSha256"] and result["imageSha256"] == package["ebootSha256"]
                and f"SELF sha256={result['imageSha256']}" in audit
                and "PASS OpenOrbis ELF, SELF and static Jaguar ISA checks" in audit, f"different package in {path}")
    return result


def verify_package(path, root, report):
    with zipfile.ZipFile(path) as archive:
        expected = {
            "OpenOrbis.Bindings.dll": report["assembly"]["sha256"],
            "modules.json": report["moduleMap"]["sha256"],
            "coverage.csv": report["manifests"][0]["sha256"],
        }
        for name, digest in expected.items():
            entry = "bindings/" + name
            require(archive.namelist().count(entry) == 1 and hashlib.sha256(archive.read(entry)).hexdigest() == digest,
                    f"different packaged {name}")
        require(json.loads(archive.read("bindings/report.json")) == report, "different packaged audit")
        for name in ("imports.csv", "coverage.md"):
            data = archive.read("bindings/" + name).decode("utf-8-sig").replace("\r\n", "\n")
            require(data == (root / name).read_text(encoding="utf-8-sig"), f"different packaged {name}")
    print(f"PASS package binding assembly, module map and reports in {path.name}")


def collect(root, sdk, check=False, package_path=None):
    report = read(root / "report.json")
    digest = hashlib.sha256((root / "coverage.csv").read_bytes()).hexdigest()
    require(report["passed"] and report["moduleMap"]["verified"] and
            report["manifests"][0]["sha256"] == digest, "unverified coverage")
    imported = {key(row): row for row in report["imports"]}
    coverage = {key(row): row for row in rows(root / "coverage.csv") if not row["reason"]}
    require(imported.keys() == coverage.keys() and len(imported) == report["totals"]["verified"] and
            all(row["verified"] and row["linkVerified"] and row["coverage"]["header"] == coverage[pair]["header"]
                and row["coverage"].get("profile", "OpenOrbis-v0.5.4") == coverage[pair]["profile"]
                for pair, row in imported.items()), "invalid static imports")
    items = {pair: dict(module=pair[0], symbol=pair[1], source=coverage[pair]["header"],
                        profile=coverage[pair]["profile"], link="True", simulator="link-only", test="",
                        hardware="unverified") for pair in sorted(imported)}
    commit = report["shadPS4"]["commit"]
    summary = dict(assemblySha256=report["assembly"]["sha256"], coverageSha256=digest, commit=commit, probes={})

    def checked(name, path, calls):
        result = run(path, commit, True)
        binary = result["emulatorSha256"]
        require(binary == summary.setdefault("emulatorSha256", binary), f"different emulator in {name}")
        dependencies = read(path / "bindings.json")
        linked = {(library, symbol) for library, functions in dependencies.items() for symbol in functions}
        seen = set()
        for row in calls:
            pair = key(row)
            require(pair in items and pair in linked and pair not in seen, f"invalid call in {name}: {pair}")
            seen.add(pair)
            status = row["simulator"]
            require(status in ("called", "called-emulator-placeholder", "called-error-path-only") and
                    row["hardware"] == "unverified", f"unsupported test result for {pair}")
            item = items[pair]
            require(item["simulator"] in ("link-only", status), f"conflicting results for {pair}")
            item["simulator"] = status
            item["test"] = "+".join(filter(None, [item["test"], name]))
        require(seen, f"empty probe {name}")
        summary["probes"][name] = len(seen)
        return result, seen, linked

    if sdk:
        base = rows(sdk / "binding-status.csv")
        require(len(base) == len(items) and {key(row) for row in base} == items.keys(),
                "SDK results do not cover the same imports")
        probes = ("BindingsProbe", "GeneratedProbe")
        require(all(row["link"] == "True" and row["hardware"] == "unverified" and
                    (row["test"] == "" if row["simulator"] == "link-only" else row["test"] in probes)
                    for row in base),
                "unexpected SDK probe")
        for name in probes:
            checked(name, sdk / "sdk" / name, [row for row in base if row["test"] == name])

    for name in ("Devices", "Services"):
        directory = root / name.lower()
        provenance = read(directory / "managed/assembly.json")
        require(provenance["assemblySha256"] == summary["assemblySha256"] and provenance["coverageSha256"] == digest
                and provenance["sdk"] == summary.setdefault("sdk", provenance["sdk"]), f"different SDK for {name}")
        managed, seen, linked = checked(name, directory / "managed", rows(directory / "calls.csv"))
        native = run(directory / "native", commit, False)
        elf = read(directory / "native/elf.json")
        require(native["emulatorSha256"] == managed["emulatorSha256"] and
                native["expectedMarkers"][:-1] == managed["expectedMarkers"][:-1] and
                native["expectedMarkers"][-1] == f"{name.upper()} C PASS exit=0" and
                managed["expectedMarkers"][-1] == f"{name.upper()} C# PASS exit=0", f"control mismatch for {name}")
        require(seen == linked and {symbol for _, symbol in seen} == set(elf["checkedImports"]) and
                elf["machine"] == "x86_64" and elf["interpreter"] is None and
                set(elf["needed"]) == {"libkernel.so", *(f"lib{module}.so" for module, _ in seen)},
                f"import mismatch for {name}")

    if sdk:
        # Require the SDK package of this exact workload version in the baseline run.
        package = f"NativeAOT.OpenOrbis.Sdk.{summary['sdk']}.nupkg"
        packages = read(sdk / "packages.json")
        require(package in packages, "different workload in SDK results")
        summary["sdkPackageSha256"] = packages[package].lower()
    if package_path:
        if sdk:
            require(hashlib.sha256(package_path.read_bytes()).hexdigest() == summary["sdkPackageSha256"],
                    "different SDK package")
        verify_package(package_path, root, report)
    summary["unique"] = dict(sorted(Counter(row["simulator"] for row in items.values()).items()))
    summary["profiles"] = {
        profile: dict(sorted(Counter(row["simulator"] for row in items.values()
                                     if row["profile"] == profile).items()))
        for profile in sorted({row["profile"] for row in items.values()})
    }
    summary["modulesLinked"] = len({module for module, _ in items})
    summary["modulesCalled"] = len({row["module"] for row in items.values() if row["test"]})
    summary["hardware"] = "unverified"
    stream = io.StringIO()
    writer = csv.DictWriter(stream, fieldnames=next(iter(items.values())).keys(), lineterminator="\n")
    writer.writeheader()
    writer.writerows(items.values())
    for name, text in (("binding-status.csv", stream.getvalue()),
                       ("probe-summary.json", json.dumps(summary, indent=2) + "\n")):
        if check:
            require((root / name).read_text(encoding="utf-8") == text, f"stale {name}")
        else:
            (root / name).write_text(text, encoding="utf-8", newline="\n")
    print(json.dumps(summary["unique"]))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2] / "evidence/bindings")
    parser.add_argument("--sdk-evidence", type=Path, help="Output directory of eng/collect-results.ps1")
    parser.add_argument("--sdk-package", type=Path, help="Optional SDK .nupkg to check in place")
    parser.add_argument("--check", action="store_true", help="Verify existing tables without rewriting them")
    args = parser.parse_args()
    collect(args.root, args.sdk_evidence, args.check, args.sdk_package)
