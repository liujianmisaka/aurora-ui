"""Compare actual designer geometry with an independent preview process."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import shutil


def tree(output):
    result = []
    parents = []
    for line in output.splitlines():
        match = re.fullmatch(r"(.*?) x=(\S+) y=(\S+) width=(\S+) height=(\S+) (.*)", line)
        if match:
            x, y, w, h = map(float, match.group(2, 3, 4, 5))
            depth = (len(line) - len(line.lstrip())) // 2
            parents = parents[:depth]
            px, py = parents[-1] if parents else (0, 0)
            parents.append((x + px, y + py))
            result.append((match[1], (x, y, x+w, y+h, px+x, py+y, px+x+w, py+y+h), match[6]))
    if not result:
        raise AssertionError(output)
    return result


def compare(label, actual, expected):
    if len(actual) != len(expected):
        raise AssertionError(f"{label}: {len(actual)} nodes vs {len(expected)}")
    for i, (got, want) in enumerate(zip(actual, expected)):
        if got[::2] != want[::2] or len(got[1]) != len(want[1]) or not all(abs(a-b) <= 1 for a,b in zip(got[1], want[1])):
            raise AssertionError(f"{label} row {i}: expected {want}, got {got}")


def main(editor, preview, out, reference):
    fixtures = Path(__file__).parent / "fixtures/designer"
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)

    def launch(tool, form, *args):
        proc = subprocess.run([tool, "--schema-dir", fixtures, "--form", form, *args],
                              capture_output=True, timeout=40, encoding="utf-8", errors="replace")
        if proc.returncode:
            raise AssertionError(f"{form} {args}: {proc.returncode}\n{proc.stdout}\n{proc.stderr}")
        return proc.stdout

    grid = out / "grid.aurora.ui"
    run = tree(launch(editor, fixtures / "device.aurora.ui", "--smoke-design", grid))
    expected = tree(launch(preview, grid, "--inspect"))
    compare("grid Run View", run, expected)
    with tempfile.TemporaryDirectory(dir=out) as temp:
        print(launch(editor, grid, "--exercise-documents", Path(temp) / "forms"))
    settings = out / "settings"
    original = fixtures.parents[2] / "templates/settings/form.aurora.ui"
    live_settings = launch(editor, original, "--exercise-settings", settings)
    shutil.copyfile(str(original) + ".preview", settings / "form.aurora.ui.preview")
    form_b = settings / "form.aurora.ui"
    compare("threshold", tree(live_settings), tree(launch(preview, form_b, "--inspect")))
    forms = [grid, fixtures / "nested.aurora.ui", form_b]
    for src, width, height in [(form_b, 720, 460), (forms[1], 440, 740), (forms[1], 720, 740)]:
        path = out / f"{src.stem}-{width}.ui"
        value = re.sub(r"width=\d+", f"width={width}", src.read_text(encoding="utf-8"), count=1)
        path.write_text(re.sub(r"height=\d+", f"height={height}", value, count=1), encoding="utf-8")
        if src == form_b:
            shutil.copyfile(str(form_b)+".preview", str(path)+".preview")
        forms.append(path)
    for form in forms:
        independent = launch(preview, form, "--inspect", "--screenshot", out / f"{form.stem}-preview.png")
        (out / f"{form.stem}-preview.txt").write_text(independent, encoding="utf-8")
        expected = tree(independent)
        if form.stem.startswith("nested"):
            width = re.search(r"width=(\d+)", form.read_text(encoding="utf-8"))[1]
            app = subprocess.check_output([reference, form, width, "740"], text=True, timeout=30)
            (out / f"{form.stem}-app.txt").write_text(app, encoding="utf-8")
            compare(f"{form} application", tree(app), expected)
        for size in ("760x520", "1040x760"):
            output = launch(editor, form, "--inspect-layout", out / f"{form.stem}-{size}.png",
                            "--workspace", size, *(["--verify-interactions"] if form in forms[:2] else []))
            (out / f"{form.stem}-{size}.txt").write_text(output, encoding="utf-8")
            design, live = output.split("Run View\n")
            compare(f"{form} {size} design", tree(design), expected)
            compare(f"{form} {size} run", tree(live), expected)
            print(f"{form.name} {size}: {len(expected)} nodes passed")
    try:
        compare("negative", [(run[0][0], (0, 0, 740, 540, 0, 0, 740, 540), run[0][2])], run[:1])
    except AssertionError:
        pass
    else:
        raise AssertionError("wrong root size went undetected")


if __name__ == "__main__":
    main(*sys.argv[1:])
