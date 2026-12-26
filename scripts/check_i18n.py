#!/usr/bin/env python3
"""Checks that every text used by the sources and the layouts exists in resources/i18n/en-US."""
import json
import pathlib
import re
import sys

root = pathlib.Path(__file__).resolve().parent.parent
used = set()
for path in (root / "tsvitch").rglob("*.[ch]pp"):
    text = path.read_text(encoding="utf-8", errors="replace")
    used.update(re.findall(r'"([\w/.-]+)"_i18n', text))
    used.update(re.findall(r'getStr\("([\w/.-]+)"[,)]', text))
for path in (root / "resources" / "xml").rglob("*.xml"):
    used.update(re.findall(r"@i18n/([\w/.-]+)", path.read_text(encoding="utf-8")))


def keys(node, prefix):
    for name, value in node.items():
        if isinstance(value, dict):
            yield from keys(value, prefix + name + "/")
        else:
            yield prefix + name


defined = set()
for path in (root / "resources" / "i18n" / "en-US").glob("*.json"):
    defined.update(keys(json.loads(path.read_text(encoding="utf-8")), path.stem + "/"))

missing = sorted(used - defined)
for key in missing:
    print("Missing text:", key, file=sys.stderr)
sys.exit(1 if missing else 0)
