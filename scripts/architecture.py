"""Enforce Aurora's source, package and private partition dependency rules."""
from collections import Counter
from pathlib import Path
import argparse
import json
import re
import sys
import zipfile


def inspect(root, package=None):
    errors = []
    stats = Counter()
    modules = {}
    edges = {}
    references = {}
    exports = {}
    sources = sorted(p for p in (root / "src").rglob("*") if p.suffix in (".ixx", ".cpp"))
    for path in sources:
        name = path.relative_to(root / "src").as_posix()
        text = path.read_text(encoding="utf-8-sig")
        unit = re.search(r"^[ \t]*(?:export\s+)?module\s+([\w.:]+);", text, re.M)
        if not unit:
            errors.append(f"{name}: missing module declaration")
            continue
        module = unit[1]
        owner = module.split(":")[0]
        imports = re.findall(r"^[ \t]*(?:export\s+)?import\s+([\w.:]+);", text, re.M)
        references[name] = {owner + i if i.startswith(":") else i for i in imports if i != "std"}
        if owner in ("aurora.core", "aurora.models", "aurora.network", "aurora.data"):
            if any(dep not in (owner, "aurora.core") for dep in imports if dep.startswith("aurora")):
                errors.append(f"{name}: dependency outside headless layer")
        if owner == "aurora.ui" and any(dep not in ("aurora.core", "aurora.models")
                                         for dep in imports if dep.startswith("aurora")):
            errors.append(f"{name}: UI depends on optional service")
        stats["duplicate_imports"] += len(imports) - len(set(imports))
        if len(imports) != len(set(imports)):
            errors.append(f"{name}: duplicate imports")
        if ":internal" in imports or module.endswith(":internal"):
            stats["umbrella"] += 1
            errors.append(f"{name}: umbrella dependency")
        native = re.search(r'#\s*include\s*[<"](?:windows|objidl|gdiplus|imm|dwmapi|d2d1|ole2|winuser|shellapi)\.h', text, re.I)
        pure = name.startswith(("layout/", "model_view/", "resources/", "widgets/")) or name in (
            "app/service_registry.cpp", "app/plugin_resolver.cpp", "app/plugin_manager.cpp")
        if owner == "aurora.ui" and path.suffix == ".cpp":
            stats["ui_units"] += 1
            if native:
                stats["native_ui_units"] += 1
            for dep in imports:
                if dep.startswith(":"):
                    stats["users" + dep] += 1
        if pure and (native or any(dep.startswith((":win", ":gdi", ":uia_", ":gpu_")) for dep in imports)):
            errors.append(f"{name}: native dependency outside platform code")
        if path.suffix == ".ixx":
            private = name.startswith("detail/")
            if not private and native:
                errors.append(f"{name}: public module exposes implementation dependencies")
            if module in modules:
                errors.append(f"{name}: duplicate interface {module}")
            modules[module] = name
            edges[module] = references[name]
            exports[module] = set(re.findall(r"^[ \t]*export\s+import\s+([\w.:]+);", text, re.M))
    for name, deps in references.items():
        for dep in deps - modules.keys():
            errors.append(f"{name}: missing interface {dep}")
    if "aurora.models" not in exports.get("aurora.ui", set()):
        errors.append("aurora.ui must re-export aurora.models")
    for primary in ("core", "ui", "network", "data", "media", "com", "webview"):
        if "aurora." + primary not in exports.get("aurora", set()):
            errors.append("facade missing aurora." + primary)
    for partition, count in stats.copy().items():
        if partition.startswith("users:") and count == stats["ui_units"]:
            errors.append(f"{partition}: private partition imported everywhere")
    if not stats["ui_units"] or "aurora" not in modules:
        errors.append("incomplete source inventory")
    active, visited = set(), set()

    def visit(module):
        if module in active or module not in modules:
            errors.append("cyclic or missing interface " + module)
            return
        if module in visited:
            return
        active.add(module)
        for dep in edges[module]:
            if dep in modules and modules[dep].startswith("detail/"):
                if not modules[module].startswith("detail/"):
                    errors.append(f"{module} requires private {dep}")
            visit(dep)
        visited.add(module)
        active.remove(module)

    for module in modules:
        visit(module)
    if package:
        with zipfile.ZipFile(package) as archive:
            names = [n.split("/src/", 1)[-1] for n in archive.namelist() if n.endswith(".ixx")]
            expected = {n for n in modules.values() if not n.startswith("detail/")}
            if set(names) != expected or len(names) != len(expected):
                errors.append("unexpected ZIP module layout " + str(set(names) ^ expected))
    return stats, errors


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--package", type=Path)
    args = parser.parse_args()
    stats, errors = inspect(args.root, args.package)
    print(json.dumps(stats, sort_keys=True))
    for error in errors:
        print(error)
    sys.exit(bool(errors))
