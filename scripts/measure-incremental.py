"""Measure an isolated change to the shared chevron helper, in a Git snapshot."""
import argparse
import json
from pathlib import Path
import re
import subprocess
import tempfile
import time
import zipfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("revision", nargs="?", default="HEAD")
    parser.add_argument("--jobs", type=int, default=8)
    options = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    commit = subprocess.check_output(
        ["git", "rev-parse", "--verify", options.revision + "^{commit}"], cwd=root, text=True
    ).strip()
    (root / "build").mkdir(exist_ok=True)
    work = Path(tempfile.mkdtemp(dir=root / "build", prefix="inc-"))
    print(work, flush=True)
    archive = work / "source.zip"
    subprocess.run(["git", "archive", "-o", archive, commit], cwd=root, check=True)
    with zipfile.ZipFile(archive) as snapshot:
        snapshot.extractall(work)

    def run(label, *args):
        start = time.perf_counter()
        log = work / (label + ".log")
        with log.open("wb") as stream:
            subprocess.run(args, cwd=work, stdout=stream, stderr=subprocess.STDOUT, check=True)
        elapsed = time.perf_counter() - start
        objects = re.findall(r"Building CXX object .*?([^\\/ ]+\.cpp)\.obj",
                             log.read_text(errors="replace"))
        return {"seconds": round(elapsed, 3), "units": len(objects), "objects": objects}

    run("configure", "cmake", "--preset", "msvc-release")
    build = ("cmake", "--build", "--preset", "msvc-release", "--target", "aurora_ui",
             "--parallel", str(options.jobs))
    result = {"commit": commit, "parallel": options.jobs, "clean": run("clean", *build)}
    result["noop"] = run("noop", *build)
    files = [p for p in (work / "src").rglob("*.ixx") if "inline void drawChevron(" in p.read_text(encoding="utf-8")]
    if len(files) != 1 or result["noop"]["units"] or not result["clean"]["units"]:
        raise RuntimeError("Unexpected inputs or non-incremental toolchain")
    path = files[0]
    before = path.read_bytes()
    if before.count(b"float quarter = size * 0.25f;") != 1:
        raise RuntimeError("Unexpected control style helper")
    path.write_bytes(before.replace(b"float quarter = size * 0.25f;", b"float quarter = size * 0.26f;"))
    result["file"] = str(path.relative_to(work))
    result["edit"] = run("edit", *build)
    if not result["edit"]["units"]:
        raise RuntimeError("No dependent object rebuilt")
    (work / "result.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
    for name in ("clean", "noop", "edit"):
        print(name, result[name]["seconds"], result[name]["units"])


if __name__ == "__main__":
    main()
