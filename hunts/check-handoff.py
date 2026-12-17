#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
"""check-handoff.py <dir>: is this directory a findings handoff the bugs
container can take in (SENDING.md)?  Reads only; Python 3.11+, no deps.
Exits 1 on an error.  It checks the shape, not the claims.

Run by the sender before announcing a handoff, and by the bugs side on the
dropzone before copying one.  It reads nothing but <dir>: it must work where
there is no checkout of the bugs repository, and it names no bug."""
import hashlib
import re
import sys
import tomllib
from pathlib import Path

KEYS = ["id", "tier", "project", "title", "where", "repro", "report", "notes"]
MAY_BE_EMPTY = {"notes"}
TIERS = {"bug", "suspect", "finding"}
INTAKE_KEYS = {"format", "project"}     # everything else is the bugs side's
MAX_FILE = 5 * 1024 * 1024
errors = []
notes = []


def err(msg):
    errors.append(msg)


def load(path):
    try:
        return tomllib.loads(path.read_text(encoding="utf-8"))
    except FileNotFoundError:
        err(f"{path.name}: missing")
    except (tomllib.TOMLDecodeError, UnicodeDecodeError) as e:
        err(f"{path.name}: {e}")
    return None


def check_files(d):
    """Only regular files and directories, none too big, checksums that hold."""
    for p in sorted(d.rglob("*")):
        rel = p.relative_to(d)
        if p.is_symlink():
            err(f"{rel}: a symbolic link; a handoff holds files, not pointers")
        elif p.is_dir():
            continue
        elif not p.is_file():
            err(f"{rel}: not a regular file")
        elif p.stat().st_size > MAX_FILE:
            err(f"{rel}: over 5 MiB; name a commit and a path instead")
    for sums in sorted(d.rglob("SHA256SUMS")):
        if sums.is_symlink() or not sums.is_file():
            continue
        for n, line in enumerate(sums.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
            m = re.fullmatch(r"([0-9a-f]{64}) [ *](.+)", line)
            where = f"{sums.relative_to(d)}:{n}"
            if not m:
                if line.strip():
                    err(f"{where}: not a sha256sum line")
                continue
            target = sums.parent / m.group(2)
            if d.resolve() not in target.resolve().parents:
                err(f"{where}: {m.group(2)} is outside the handoff")
            elif target.is_symlink() or not target.is_file():
                err(f"{where}: {m.group(2)} is missing")
            elif hashlib.sha256(target.read_bytes()).hexdigest() != m.group(1):
                err(f"{where}: {m.group(2)} does not match its checksum")


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    d = Path(sys.argv[1])
    name = d.resolve().name
    if not d.is_dir():
        sys.exit(f"{d}: not a directory")
    if not re.fullmatch(r"\d{4}-\d{2}-\d{2}-[a-z0-9][a-z0-9-]*", name):
        err(f"directory name '{name}' is not <YYYY-MM-DD>-<slug>")
    report = d / "REPORT.md"
    if not report.is_file() or report.is_symlink():
        err("REPORT.md: missing")
        headings = []
    else:
        headings = [re.sub(r"^#+\s*", "", line).strip()
                    for line in report.read_text(encoding="utf-8", errors="replace").splitlines()
                    if line.startswith("#")]

    intake = load(d / "intake.toml")
    if intake is not None:
        if intake.get("format") != "findings":
            err('intake.toml: format must be "findings"')
        if "project" in intake and not (isinstance(intake["project"], str) and intake["project"].strip()):
            err("intake.toml: project must be a non-empty string")
        for k in intake:
            if k not in INTAKE_KEYS:
                err(f"intake.toml: '{k}' is written by the bugs side, not the sender")

    findings = (load(d / "findings.toml") or {}).get("finding", [])
    if not isinstance(findings, list) or not all(isinstance(f, dict) for f in findings):
        err("findings.toml: 'finding' must be an array of tables ([[finding]])")
        findings = []
    elif not findings:
        err("findings.toml: no [[finding]]")
    seen = set()
    for i, f in enumerate(findings, 1):
        name_f = f.get("id") if isinstance(f.get("id"), str) and f.get("id") else f"finding {i}"
        for k in f:
            if k not in KEYS:
                err(f"{name_f}: unknown key '{k}'")
            elif not isinstance(f[k], str):
                err(f"{name_f}: '{k}' must be a string")
        for k in KEYS:
            if k not in f:
                err(f"{name_f}: '{k}' is missing")
            elif k not in MAY_BE_EMPTY and not str(f[k]).strip():
                err(f"{name_f}: '{k}' is empty")
        if f.get("tier") not in TIERS:
            err(f"{name_f}: tier must be one of {', '.join(sorted(TIERS))}")
        if not re.fullmatch(r"[a-z0-9][a-z0-9-]*", str(f.get("id", ""))):
            err(f"{name_f}: id must be lowercase kebab-case")
        if f.get("id") in seen:
            err(f"{name_f}: id used twice")
        seen.add(f.get("id"))
        if isinstance(intake, dict) and intake.get("project") and f.get("project") != intake["project"]:
            err(f"{name_f}: project '{f.get('project')}' is not intake.toml's '{intake['project']}'")
        rep = f.get("report")
        if isinstance(rep, str) and rep.strip() and headings and not any(h.startswith(rep.strip()) for h in headings):
            notes.append(f"{name_f}: no heading of REPORT.md starts with its report, '{rep.strip()}'")

    check_files(d)
    for n in notes:
        print(f"note: {n}")
    for e in errors:
        print(f"error: {e}")
    print(f"{name}: {len(findings)} findings, {len(errors)} errors")
    sys.exit(1 if errors else 0)


main()
