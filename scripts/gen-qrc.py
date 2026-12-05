#!/usr/bin/env python3
"""Regenerate resources/resources.qrc from the files under resources/icons and resources/themes."""
from pathlib import Path

root = Path(__file__).resolve().parent.parent / "resources"
files = sorted(
    p.relative_to(root).as_posix()
    for sub in ("icons", "themes")
    for p in (root / sub).rglob("*")
    if p.is_file() and p.suffix in {".svg", ".json", ".png"}
)
lines = ["<RCC>", '    <qresource prefix="/">']
lines += [f"        <file>{f}</file>" for f in files]
lines += ["    </qresource>", "</RCC>", ""]
(root / "resources.qrc").write_text("\n".join(lines))
print(f"wrote {len(files)} entries to {root / 'resources.qrc'}")
