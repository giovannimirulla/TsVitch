#!/usr/bin/env python3
"""Checks that every text used by the sources and the layouts exists in resources/i18n/en-US,
and that the translations keep its placeholders."""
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
            yield prefix + name, value


def load(folder):
    texts = {}
    for path in folder.glob("*.json"):
        texts.update(keys(json.loads(path.read_text(encoding="utf-8")), path.stem + "/"))
    return texts


def placeholders(text):
    return sorted(re.findall(r"\{\d*\}", text))


defined = load(root / "resources" / "i18n" / "en-US")
wrong = False
for folder in sorted((root / "resources" / "i18n").iterdir()):
    for key, text in load(folder).items():
        if key == "tsvitch/xtream/action/search":
            continue  # may have {} for the word order, see HomeLive::updateLabels
        if key in defined and placeholders(text) != placeholders(defined[key]):
            print("Different placeholders:", folder.name, key, file=sys.stderr)
            wrong = True

missing = sorted(used - defined.keys())
for key in missing:
    print("Missing text:", key, file=sys.stderr)
sys.exit(1 if missing or wrong else 0)
