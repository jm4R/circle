#!/usr/bin/env python3
"""Check an ELF Circle library against the reviewed public ABI owner families."""

import argparse
from pathlib import Path
import re
import subprocess
import sys


def undeclared_types(headers, types):
    """Exported classes of the public headers that the allowlist forgot."""
    known = {name.split("<")[0].rsplit("::", 1)[-1] for name in types}
    declared = {
        name for header in headers.rglob("*.hpp")
        for name in re.findall(r"^\s*(?:class|struct) CIRCLE_API (\w+)",
                               header.read_text(encoding="utf-8"), re.MULTILINE)
    }
    return sorted(declared - known)


def audit(library, allowlist, headers, nm, cxxfilt):
    types = set()
    functions = set()
    for line in allowlist.read_text().splitlines():
        if not line or line.startswith("#"):
            continue
        kind, name = line.split(" ", 1)
        if kind == "type":
            types.add(name)
        elif kind == "function":
            functions.add(name)
        else:
            raise ValueError(f"unknown allowlist entry: {line}")
    forgotten = undeclared_types(headers, types)
    if forgotten:
        print("Public types missing from the allowlist:", file=sys.stderr)
        print("\n".join(forgotten), file=sys.stderr)
        return 1
    listing = subprocess.run(
        [nm, "--dynamic", "--defined-only", "--format=posix", str(library)],
        check=True, capture_output=True, text=True,
    ).stdout
    mangled = [line.split()[0] for line in listing.splitlines() if line.strip()]
    if not mangled:
        raise ValueError("the library has no exported symbols")
    symbols = subprocess.run(
        [cxxfilt], input="\n".join(mangled) + "\n", check=True,
        capture_output=True, text=True,
    ).stdout.splitlines()
    prefixes = (
        "typeinfo for ", "typeinfo name for ", "vtable for ", "VTT for ",
        "non-virtual thunk to ", "virtual thunk to ", "construction vtable for ",
    )
    unexpected = []
    for symbol in symbols:
        name = symbol
        metadata = False
        for prefix in prefixes:
            if name.startswith(prefix):
                name = name[len(prefix):]
                metadata = prefix not in ("non-virtual thunk to ", "virtual thunk to ")
                break
        if metadata:
            allowed = name in types
        else:
            allowed = any(name.startswith(owner + "::") for owner in types)
            allowed = allowed or any(
                name.startswith(function + "(") or name.startswith(function + "[abi:")
                for function in functions
            )
        if not allowed:
            unexpected.append(symbol)
    if unexpected:
        print("Unreviewed exported symbols:", file=sys.stderr)
        print("\n".join(sorted(set(unexpected))), file=sys.stderr)
        return 1
    print(f"ABI allowlist passed: {len(symbols)} exported symbols")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path)
    parser.add_argument("--allowlist", type=Path,
                        default=Path(__file__).resolve().parents[1] / "cmake/public-symbols.txt")
    parser.add_argument("--headers", type=Path,
                        default=Path(__file__).resolve().parents[1] / "include")
    parser.add_argument("--nm", default="nm")
    parser.add_argument("--cxxfilt", default="c++filt")
    args = parser.parse_args()
    try:
        return audit(args.library, args.allowlist, args.headers, args.nm, args.cxxfilt)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"ABI audit failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
