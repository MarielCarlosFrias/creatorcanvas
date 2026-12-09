#!/usr/bin/env python3
"""Validate CreatorCanvas locale catalogs.

Checks:
  1. every JSON under resources/locales parses;
  2. every locale has exactly the same flattened keys as en;
  3. every catalog file is listed in resources/locales.qrc.
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOCALES = ROOT / "resources" / "locales"
QRC = ROOT / "resources" / "locales.qrc"


def flatten(obj, prefix=""):
    out = {}
    if isinstance(obj, dict):
        for key, value in obj.items():
            name = f"{prefix}.{key}" if prefix else str(key)
            out.update(flatten(value, name))
    else:
        out[prefix] = obj
    return out


def main() -> int:
    catalogs = sorted(p for p in LOCALES.rglob("*.json") if p.is_file())
    if not catalogs:
        print(f"no locale catalogs found under {LOCALES}", file=sys.stderr)
        return 1

    reference = LOCALES / "en"
    if not (reference / "common.json").exists():
        print("missing reference locale en/common.json", file=sys.stderr)
        return 1

    qrc_text = QRC.read_text(encoding="utf-8")
    qrc_files = set(re.findall(r"<file>([^<]+)</file>", qrc_text))
    problems = []

    for path in catalogs:
        rel = path.relative_to(ROOT).as_posix()
        qrc_entry = path.relative_to(ROOT / "resources").as_posix()
        if qrc_entry not in qrc_files:
            problems.append(f"{rel}: not listed in resources/locales.qrc")
        try:
            flatten(json.loads(path.read_text(encoding="utf-8")))
        except Exception as exc:
            problems.append(f"{rel}: invalid JSON: {exc}")

    en_keys = {}
    for path in sorted((reference).glob("*.json")):
        en_keys.update(flatten(json.loads(path.read_text(encoding="utf-8")), path.stem))

    for locale_dir in sorted(p for p in LOCALES.iterdir() if p.is_dir() and p.name != "en"):
        locale_keys = {}
        for path in sorted(locale_dir.glob("*.json")):
            try:
                locale_keys.update(flatten(json.loads(path.read_text(encoding="utf-8")), path.stem))
            except Exception as exc:
                problems.append(f"{path.relative_to(ROOT).as_posix()}: invalid JSON: {exc}")
        missing = sorted(set(en_keys) - set(locale_keys))
        extra = sorted(set(locale_keys) - set(en_keys))
        if missing:
            problems.append(f"{locale_dir.name}: missing {len(missing)} keys, e.g. {missing[:5]}")
        if extra:
            problems.append(f"{locale_dir.name}: extra {len(extra)} keys, e.g. {extra[:5]}")

    if problems:
        for problem in problems:
            print(f"locale error: {problem}", file=sys.stderr)
        return 1
    print(f"locales OK: {len(catalogs)} catalogs, {len(en_keys)} reference keys")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
