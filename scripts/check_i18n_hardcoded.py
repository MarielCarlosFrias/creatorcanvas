#!/usr/bin/env python3
"""Scan Qt UI calls for likely user-visible hardcoded strings.

Report-only by default; pass --strict to return non-zero. Construction strings
that are immediately replaced by retranslateUi() still need manual triage.
Numeric/property placeholders, symbols and product names are skipped.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
UI = ROOT / "src" / "ui"
VALUE = r'((?:[^"\\]|\\.)+)'
PATTERNS = [
    re.compile(rf'setText\s*\(\s*QStringLiteral\("{VALUE}"'),
    re.compile(rf'setWindowTitle\s*\(\s*QStringLiteral\("{VALUE}"'),
    re.compile(rf'setPlaceholderText\s*\(\s*QStringLiteral\("{VALUE}"'),
    re.compile(rf'setToolTip\s*\(\s*QStringLiteral\("{VALUE}"'),
    re.compile(rf'setTitle\s*\(\s*QStringLiteral\("{VALUE}"'),
    re.compile(rf'addItem\s*\(\s*QStringLiteral\("{VALUE}"'),
    re.compile(rf'addTab\s*\(\s*QStringLiteral\("{VALUE}"'),
    re.compile(rf'addRow\s*\(\s*QStringLiteral\("{VALUE}"'),
    re.compile(rf'new QLabel\s*\(\s*QStringLiteral\("{VALUE}"'),
    re.compile(rf'new QPushButton\s*\(\s*QStringLiteral\("{VALUE}"'),
    re.compile(rf'new QCheckBox\s*\(\s*QStringLiteral\("{VALUE}"'),
]
PROPER_NAMES = {"CreatorCanvas", "PNG", "JPEG", "WebP", "PDF", "SVG", "Qt"}


def has_words(value: str) -> bool:
    if value in PROPER_NAMES or not any(ch.isalpha() for ch in value):
        return False
    if len(value.strip()) == 1:
        return False
    if re.fullmatch(r"[\d\s.,%°:+xX/×()-]+", value):
        return False
    return True


def scan() -> list[str]:
    findings: list[str] = []
    for path in sorted(UI.rglob("*.cpp")):
        for lineno, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
            for pattern in PATTERNS:
                match = pattern.search(line)
                if not match or not has_words(match.group(1)):
                    continue
                value = match.group(1).replace(r'\"', '"')
                findings.append(f"{path.relative_to(ROOT)}:{lineno}: {value}")
                break
    return findings


def main() -> int:
    findings = scan()
    for finding in findings:
        print(finding)
    print(f"\n{len(findings)} candidate(s); verify retranslateUi()/allowlist before failing CI.", file=sys.stderr)
    return 1 if findings and "--strict" in sys.argv else 0


if __name__ == "__main__":
    raise SystemExit(main())
