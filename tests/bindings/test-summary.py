"""Negative checks for the committed binding evidence. No files are written."""
import argparse
from pathlib import Path
from unittest.mock import patch

import summarize


def reject(path, change, expected):
    name = "rows" if path.endswith(".csv") else "read"
    original = getattr(summarize, name)

    def changed(source):
        value = original(source)
        if source == root / path:
            change(value)
        return value

    with patch.object(summarize, name, side_effect=changed):
        try:
            summarize.collect(root, sdk, check=True)
        except ValueError as exc:
            if expected not in str(exc):
                raise
            print("PASS rejected", expected)
        else:
            raise AssertionError(f"accepted an invalid {path}")


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[2] / "evidence/bindings"
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk-evidence", type=Path, default=root.parent / "preview.3")
    sdk = parser.parse_args().sdk_evidence
    summarize.collect(root, sdk, check=True)
    reject("devices/managed/assembly.json", lambda r: r.update(assemblySha256="bad"), "different SDK")
    reject("devices/native/result.json", lambda r: r.update(guestExitCode=1), "unverified guest output")
    reject("services/native/elf.json", lambda r: r.update(interpreter="/bad"), "import mismatch")
    reject("services/managed/package.json", lambda r: r.update(pkgSha256="bad"), "different package")
    reject("services/managed/result.json", lambda r: r.update(expectedMarkers=["missing"]), "unverified guest output")
    reject("services/managed/bindings.json", lambda r: r.update(SceRtc=[]), "invalid call")
    reject("services/calls.csv", lambda r: r[0].update(hardware="verified"), "unsupported test result")
    reject("services/calls.csv", lambda r: r.pop(), "import mismatch")
    reject("services/calls.csv", lambda r: r.append(r[0]), "invalid call")
