"""Exercise the dependency checks against isolated, intentionally invalid source trees."""
from pathlib import Path
from tempfile import TemporaryDirectory
import shutil

from architecture import inspect


def main():
    repo = Path(__file__).resolve().parents[1]
    with TemporaryDirectory() as staging:
        root = Path(staging)
        shutil.copytree(repo / "src", root / "src")
        _, errors = inspect(root)
        if errors:
            raise RuntimeError(errors)
        cases = [
            ("models.ixx", "import std;", "import aurora.ui;", "outside headless layer"),
            ("aurora.ui.ixx", "export import aurora.models;", "import aurora.models;", "must re-export"),
            ("aurora.ixx", "export import aurora.core;", "import aurora.core;", "facade missing"),
            ("widget.ixx", "import std;", "import :win_window;", "requires private"),
            ("widget.ixx", "import std;", "import :widget;", "cyclic"),
            ("widgets/rich_text_editor.cpp", "import :editing;", "import :missing;", "missing interface"),
            ("widgets/rich_text_editor.cpp", "import :editing;", "import :win_window;", "native dependency"),
            ("widgets/rich_text_editor.cpp", "import :editing;", "import std;", "duplicate imports"),
        ]
        for name, before, after, expected in cases:
            path = root / "src" / name
            original = path.read_text(encoding="utf-8")
            path.write_text(original.replace(before, after), encoding="utf-8")
            _, errors = inspect(root)
            if not any(expected in message for message in errors):
                raise RuntimeError(f"{name}: expected {expected}, got {errors}")
            path.write_text(original, encoding="utf-8")
        print(f"Architecture rejected {len(cases)} invalid changes")


if __name__ == "__main__":
    main()
