#!/usr/bin/env python3
"""Set the project version in VERSION (and the vcpkg manifest) and report the new value."""

import pathlib
import re
import sys


def main() -> int:
    root = pathlib.Path(__file__).resolve().parent.parent
    if len(sys.argv) != 2:
        print("usage: bump-version.py <major.minor.patch>", file=sys.stderr)
        return 2
    version = sys.argv[1]
    if not re.fullmatch(r"\d+\.\d+\.\d+", version):
        print(f"not a SemVer MAJOR.MINOR.PATCH version: {version}", file=sys.stderr)
        return 2

    version_file = root / "VERSION"
    version_file.write_text(version + "\n", encoding="utf-8", newline="\n")

    manifest = root / "vcpkg.json"
    if manifest.exists():
        text = manifest.read_text(encoding="utf-8")
        updated = re.sub(r'("version"\s*:\s*")[^"]*(")', rf"\g<1>{version}\g<2>", text, count=1)
        manifest.write_text(updated, encoding="utf-8", newline="\n")

    print(version)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
