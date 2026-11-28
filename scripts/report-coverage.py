#!/usr/bin/env python3
"""Parse Cobertura XML coverage for src/core/ and report overall + changed-lines coverage.

Writes a Markdown summary to stdout and appends it to $GITHUB_STEP_SUMMARY when set.
"""

from __future__ import annotations

import argparse
import os
import pathlib
import re
import subprocess
import xml.etree.ElementTree as ET


def normalize_path(raw: str) -> str:
    p = raw.replace("\\", "/")
    idx = p.lower().find("src/core/")
    if idx >= 0:
        return p[idx:]
    return p


def parse_cobertura(xml_path: pathlib.Path) -> dict[str, dict[int, int]]:
    tree = ET.parse(xml_path)
    root = tree.getroot()
    files: dict[str, dict[int, int]] = {}
    for cls in root.findall(".//class"):
        filename = normalize_path(cls.attrib.get("filename", ""))
        if not filename.startswith("src/core/"):
            continue
        line_map = files.setdefault(filename, {})
        for line in cls.findall("./lines/line"):
            num = int(line.attrib["number"])
            hits = int(line.attrib["hits"])
            line_map[num] = max(line_map.get(num, 0), hits)
    return files


def changed_lines_by_file(base_ref: str) -> dict[str, set[int]]:
    if not base_ref:
        return {}
    proc = subprocess.run(
        ["git", "diff", "--unified=0", f"{base_ref}...HEAD", "--", "src/core"],
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    if proc.returncode != 0:
        return {}

    changed: dict[str, set[int]] = {}
    current_file = ""
    hunk_re = re.compile(r"^@@ -\d+(?:,\d+)? \+(\d+)(?:,(\d+))? @@")
    for line in proc.stdout.splitlines():
        if line.startswith("+++ b/"):
            current_file = line[6:].strip()
        elif current_file and line.startswith("@@ "):
            m = hunk_re.match(line)
            if m:
                start = int(m.group(1))
                count = int(m.group(2)) if m.group(2) is not None else 1
                if count > 0:
                    changed.setdefault(current_file, set()).update(range(start, start + count))
    return changed


def main() -> int:
    parser = argparse.ArgumentParser(description="Summarize Cobertura XML coverage for src/core.")
    parser.add_argument("--xml", required=True, help="Path to Cobertura XML file.")
    parser.add_argument("--base-ref", default="", help="Git base ref for changed-lines coverage.")
    parser.add_argument("--target-pct", type=float, default=80.0, help="Target changed-lines coverage percent.")
    args = parser.parse_args()

    xml_path = pathlib.Path(args.xml)
    if not xml_path.exists():
        print(f"Coverage XML not found: {xml_path}")
        return 1

    cov = parse_cobertura(xml_path)
    total_valid = 0
    total_hit = 0

    lines = [
        "## Core Unit-Test Line Coverage (`src/core/`)",
        "",
        "| File | Covered Lines | Executable Lines | Coverage |",
        "|---|---:|---:|---:|",
    ]
    for fname in sorted(cov):
        lmap = cov[fname]
        valid = len(lmap)
        hit = sum(1 for h in lmap.values() if h > 0)
        total_valid += valid
        total_hit += hit
        pct = (100.0 * hit / valid) if valid else 0.0
        lines.append(f"| `{fname}` | {hit} | {valid} | {pct:.1f}% |")

    overall_pct = (100.0 * total_hit / total_valid) if total_valid else 0.0
    lines.append(f"| **Total** | **{total_hit}** | **{total_valid}** | **{overall_pct:.1f}%** |")
    lines.append("")

    changed = changed_lines_by_file(args.base_ref)
    if changed:
        ch_valid = 0
        ch_hit = 0
        for fname, diff_lines in changed.items():
            lmap = cov.get(fname, {})
            for ln in diff_lines:
                if ln in lmap:
                    ch_valid += 1
                    if lmap[ln] > 0:
                        ch_hit += 1
        if ch_valid > 0:
            ch_pct = 100.0 * ch_hit / ch_valid
            badge = "PASS" if ch_pct >= args.target_pct else "BELOW TARGET"
            lines.append(
                f"**Changed executable lines in `src/core/`:** {ch_hit}/{ch_valid} "
                f"(**{ch_pct:.1f}%** — {badge}, target >= {args.target_pct:.0f}%)"
            )
            lines.append("")

    report = "\n".join(lines)
    print(report)

    summary_path = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary_path:
        with open(summary_path, "a", encoding="utf-8") as fh:
            fh.write(report + "\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
