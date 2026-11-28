#!/usr/bin/env python3
"""Compute C++ complexity metrics, PR deltas vs. base ref, and commit quality trends.

Writes a Markdown summary to stdout and appends it to $GITHUB_STEP_SUMMARY when set.
Exits non-zero when --fail-on-regression is set and a newly added or worsened function
exceeds the hard cyclomatic complexity ceiling (default: 20).
"""

from __future__ import annotations

import argparse
import os
import pathlib
import subprocess
import sys
from dataclasses import dataclass

import lizard


CPP_EXTS = {".h", ".hpp", ".c", ".cpp"}


@dataclass(frozen=True)
class FuncMetric:
    file: str
    name: str
    ccn: int
    nloc: int
    line: int

    @property
    def key(self) -> tuple[str, str]:
        return (self.file, self.name)


def list_src_files(root: pathlib.Path) -> list[pathlib.Path]:
    return sorted(
        p for p in root.rglob("*") if p.is_file() and p.suffix.lower() in CPP_EXTS
    )


def analyze_workspace(src_root: pathlib.Path) -> list[FuncMetric]:
    metrics: list[FuncMetric] = []
    for path in list_src_files(src_root):
        rel = path.as_posix()
        info = lizard.analyze_file(str(path))
        for fn in info.function_list:
            metrics.append(
                FuncMetric(
                    file=rel,
                    name=fn.name,
                    ccn=fn.cyclomatic_complexity,
                    nloc=fn.nloc,
                    line=fn.start_line,
                )
            )
    return metrics


def git_output(args: list[str]) -> str | None:
    proc = subprocess.run(
        ["git", *args], capture_output=True, text=True, encoding="utf-8", errors="replace"
    )
    if proc.returncode != 0:
        return None
    return proc.stdout


def analyze_git_ref(ref: str, src_dir: str) -> list[FuncMetric] | None:
    if git_output(["rev-parse", "--verify", f"{ref}^{{commit}}"]) is None:
        return None

    tree_out = git_output(["ls-tree", "-r", "--name-only", ref, src_dir])
    if tree_out is None:
        return None

    metrics: list[FuncMetric] = []
    for rel in sorted(line.strip() for line in tree_out.splitlines() if line.strip()):
        if pathlib.Path(rel).suffix.lower() not in CPP_EXTS:
            continue
        content = git_output(["show", f"{ref}:{rel}"])
        if content is None:
            continue
        info = lizard.analyze_file.analyze_source_code(rel, content)
        for fn in info.function_list:
            metrics.append(
                FuncMetric(
                    file=rel,
                    name=fn.name,
                    ccn=fn.cyclomatic_complexity,
                    nloc=fn.nloc,
                    line=fn.start_line,
                )
            )
    return metrics


def summarize(metrics: list[FuncMetric]) -> tuple[int, int, float, int]:
    if not metrics:
        return (0, 0, 0.0, 0)
    total_nloc = sum(m.nloc for m in metrics)
    avg_ccn = sum(m.ccn for m in metrics) / len(metrics)
    max_ccn = max(m.ccn for m in metrics)
    return (len(metrics), total_nloc, avg_ccn, max_ccn)


def commit_quality_trend(limit: int = 30) -> dict[str, int]:
    log = git_output(["log", f"-n{limit}", "--pretty=format:%s"]) or ""
    counts = {"feat": 0, "fix": 0, "perf": 0, "refactor": 0, "test": 0, "ci": 0, "other": 0}
    for subject in log.splitlines():
        prefix = subject.split(":", 1)[0].split("(", 1)[0].strip().lower()
        if prefix in counts:
            counts[prefix] += 1
        else:
            counts["other"] += 1
    return counts


def fmt_delta(current: float, previous: float, is_int: bool = False) -> str:
    diff = current - previous
    if abs(diff) < 1e-9:
        return "0"
    sign = "+" if diff > 0 else ""
    return f"{sign}{int(round(diff))}" if is_int else f"{sign}{diff:.2f}"


def main() -> int:
    parser = argparse.ArgumentParser(description="Report C++ complexity and quality trends.")
    parser.add_argument("--src-dir", default="src", help="Source directory to analyze.")
    parser.add_argument("--base-ref", default="", help="Git base ref for PR delta comparison.")
    parser.add_argument("--warn-ccn", type=int, default=15, help="Warning threshold for function CCN.")
    parser.add_argument("--warn-nloc", type=int, default=80, help="Warning threshold for function NLOC.")
    parser.add_argument(
        "--max-new-ccn",
        type=int,
        default=20,
        help="Hard limit for newly introduced or worsened function CCN.",
    )
    parser.add_argument(
        "--fail-on-regression",
        action="store_true",
        help="Exit non-zero if any newly introduced or worsened function exceeds --max-new-ccn.",
    )
    args = parser.parse_args()

    head_metrics = analyze_workspace(pathlib.Path(args.src_dir))
    base_metrics = analyze_git_ref(args.base_ref, args.src_dir) if args.base_ref else None
    if args.fail_on_regression and args.base_ref and base_metrics is None:
        print(
            f"ERROR: Could not load base ref '{args.base_ref}' for complexity regression check "
            "(ensure fetch-depth: 0 and that the base ref exists).",
            file=sys.stderr,
        )
        return 1

    h_cnt, h_nloc, h_avg, h_max = summarize(head_metrics)

    lines: list[str] = ["## Code Quality & Complexity Report", ""]
    if base_metrics is not None:
        b_cnt, b_nloc, b_avg, b_max = summarize(base_metrics)
        lines += [
            f"Comparing `HEAD` against `{args.base_ref}` across `{args.src_dir}/`:",
            "",
            "| Metric | Base | PR Head | Delta |",
            "|---|---:|---:|---:|",
            f"| Functions analyzed | {b_cnt} | {h_cnt} | {fmt_delta(h_cnt, b_cnt, True)} |",
            f"| Function NLOC | {b_nloc} | {h_nloc} | {fmt_delta(h_nloc, b_nloc, True)} |",
            f"| Avg Cyclomatic Complexity (CCN) | {b_avg:.2f} | {h_avg:.2f} | {fmt_delta(h_avg, b_avg)} |",
            f"| Max Cyclomatic Complexity (CCN) | {b_max} | {h_max} | {fmt_delta(h_max, b_max, True)} |",
            "",
        ]
    else:
        lines += [
            f"Snapshot across `{args.src_dir}/`:",
            "",
            "| Metric | Value |",
            "|---|---:|",
            f"| Functions analyzed | {h_cnt} |",
            f"| Function NLOC | {h_nloc} |",
            f"| Avg Cyclomatic Complexity (CCN) | {h_avg:.2f} |",
            f"| Max Cyclomatic Complexity (CCN) | {h_max} |",
            "",
        ]

    # Identify new/worsened functions exceeding thresholds.
    base_by_key: dict[tuple[str, str], int] = {}
    if base_metrics is not None:
        for m in base_metrics:
            base_by_key[m.key] = max(base_by_key.get(m.key, 0), m.ccn)

    regressions: list[tuple[FuncMetric, int | None]] = []
    warnings: list[FuncMetric] = []
    for m in head_metrics:
        if m.ccn > args.warn_ccn or m.nloc > args.warn_nloc:
            warnings.append(m)
        if base_metrics is not None and m.ccn > args.max_new_ccn:
            prev = base_by_key.get(m.key)
            if prev is None or m.ccn > prev:
                regressions.append((m, prev))

    if regressions:
        lines += [
            f"### Complexity Regressions (new/worsened CCN > {args.max_new_ccn})",
            "",
            "| File | Function | Line | Base CCN | PR CCN | NLOC |",
            "|---|---|---:|---:|---:|---:|",
        ]
        for m, prev in regressions:
            prev_str = "new" if prev is None else str(prev)
            lines.append(f"| `{m.file}` | `{m.name}` | {m.line} | {prev_str} | **{m.ccn}** | {m.nloc} |")
        lines.append("")
    elif base_metrics is not None:
        lines += [f"No newly introduced or worsened functions exceed CCN > {args.max_new_ccn}.", ""]

    # Top 5 hotspots for continuous visibility.
    top_hotspots = sorted(head_metrics, key=lambda m: (m.ccn, m.nloc), reverse=True)[:5]
    lines += [
        "### Top 5 Complexity Hotspots",
        "",
        "| File | Function | Line | CCN | NLOC |",
        "|---|---|---:|---:|---:|",
    ]
    for m in top_hotspots:
        lines.append(f"| `{m.file}` | `{m.name}` | {m.line} | {m.ccn} | {m.nloc} |")
    lines.append("")

    # Commit trend over last 30 commits.
    trend = commit_quality_trend(30)
    ratio = f"{trend['fix'] / trend['feat']:.2f}" if trend["feat"] > 0 else "n/a"
    lines += [
        "### Recent Commit Quality Trend (last 30 commits)",
        "",
        f"`feat`: **{trend['feat']}** · `fix`: **{trend['fix']}** · `perf`: **{trend['perf']}** · "
        f"`refactor`: **{trend['refactor']}** · `test`: **{trend['test']}** · `ci`: **{trend['ci']}** "
        f"(`fix/feat` ratio: **{ratio}**)",
        "",
    ]

    report = "\n".join(lines)
    print(report)

    summary_path = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary_path:
        with open(summary_path, "a", encoding="utf-8") as fh:
            fh.write(report + "\n")

    if args.fail_on_regression and regressions:
        print(
            f"ERROR: {len(regressions)} newly introduced or worsened function(s) exceed CCN > {args.max_new_ccn}.",
            file=sys.stderr,
        )
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
