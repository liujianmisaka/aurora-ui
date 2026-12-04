#!/usr/bin/env python3
"""Convert tests/examples/benchmarks to consume the real `aurora` module (MSVC)."""
from __future__ import annotations

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
INCLUDE_RE = re.compile(r'^\s*#\s*include\b')
AURORA_INCLUDE_RE = re.compile(r'#\s*include\s*[<"](?:aurora/|include/aurora/)')


def convert(path: Path) -> None:
    lines = path.read_text(encoding="utf-8").splitlines()
    includes = [line.strip() for line in lines if INCLUDE_RE.match(line) and not AURORA_INCLUDE_RE.search(line)]
    body = "\n".join(line for line in lines if not INCLUDE_RE.match(line)).strip()
    # Remove an old import line if this is a re-run.
    body = "\n".join(line for line in body.splitlines() if line.strip() not in {"import aurora;", "import std;"}).strip()
    out = list(includes)
    if out:
        out.append("")
    out.append("import aurora;")
    out.append("")
    out.append(body)
    out.append("")
    path.write_text("\n".join(out), encoding="utf-8", newline="\n")
    print(f"rewrote {path.relative_to(ROOT)}")


def main() -> None:
    for path in sorted(
        list((ROOT / "tests").glob("*.cpp"))
        + list((ROOT / "examples").rglob("*.cpp"))
        + list((ROOT / "benchmarks").glob("*.cpp"))
        + list((ROOT / "tests" / "module").glob("*.cpp"))
    ):
        convert(path)
    framework = ROOT / "tests" / "aurora_test.hpp"
    text = "\n".join(
        line for line in framework.read_text(encoding="utf-8").splitlines()
        if not AURORA_INCLUDE_RE.search(line)
    )
    framework.write_text(text + "\n", encoding="utf-8", newline="\n")
    print("cleaned tests/aurora_test.hpp")


if __name__ == "__main__":
    main()
