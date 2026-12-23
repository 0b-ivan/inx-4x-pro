#!/usr/bin/env python3
"""Entscheidet, ob ein Stand von main als Release veröffentlicht wird.

Veröffentlicht wird nur, wenn sich seit dem höchsten Versions-Tag etwas
geändert hat, das in die Firmware eingeht. Die Version folgt aus den
Conventional-Commit-Titeln: `!` oder "BREAKING CHANGE" hebt die Hauptversion,
`feat` die Nebenversion, alles andere die Patchversion. Steht unter
[crossplay] in platformio.ini eine höhere Version als im letzten Tag, gilt
diese.

  release_plan.py           nur entscheiden
  release_plan.py --apply   zusätzlich Version und Release-Notes für den Build
                            in den Arbeitsbaum schreiben (nicht committen)

Das Ergebnis geht als `release=` und `tag=` nach $GITHUB_OUTPUT.
"""

import os
import re
import subprocess
import sys
from pathlib import Path

# Was in das Firmware-Image eingeht. Alles andere löst kein Release aus.
FIRMWARE_PATHS = [
    "src",
    "lib",
    "freeink-sdk",
    "scripts",
    "assets_local/avatar",
    "platformio.ini",
    "partitions.csv",
    ":(exclude)*.md",
]
NOTES = Path("docs/release-notes.md")
INI = Path("platformio.ini")
INTRO = "CrossPlay release for **Xteink X4 Pro**."
STABLE_TAG = re.compile(r"v(\d+)\.(\d+)\.(\d+)")
TITLE = re.compile(r"(?P<type>\w+)(\([^)]*\))?(?P<breaking>!)?:\s*(?P<text>.+)")
VERSION_LINE = re.compile(r"(?ms)^(\[crossplay\]$[^\[]*?^version *= *)(\S+)")


def git(*args):
    return subprocess.run(["git", *args], check=True, capture_output=True, text=True).stdout


def is_ancestor(older, newer):
    return subprocess.run(["git", "merge-base", "--is-ancestor", older, newer]).returncode == 0


def dotted(version):
    return ".".join(map(str, version))


def latest_tag():
    found = []
    for name in git("tag", "--list", "v*").split():
        match = STABLE_TAG.fullmatch(name)
        if match:
            found.append((tuple(map(int, match.groups())), name))
    return max(found) if found else (None, None)


def commits_since(tag):
    log = git("log", "--no-merges", "--format=%s%x1f%b%x1e", f"{tag}..HEAD", "--", *FIRMWARE_PATHS)
    return [entry.strip("\n").split("\x1f", 1) for entry in log.split("\x1e") if entry.strip()]


def bump(version, commits):
    major, minor, patch = version
    level = 0
    for subject, body in commits:
        match = TITLE.match(subject)
        if re.search(r"(?m)^BREAKING[ -]CHANGE:", body) or (match and match["breaking"]):
            return (major + 1, 0, 0)
        if match and match["type"] == "feat":
            level = 1
    return (major, minor + 1, 0) if level else (major, minor, patch + 1)


def plan():
    """Gibt (Version oder None, Commits, Begründung) zurück."""
    match = VERSION_LINE.search(INI.read_text())
    if not match:
        sys.exit("keine [crossplay] version in platformio.ini")
    declared = tuple(map(int, match[2].split(".")))

    released, tag = latest_tag()
    if tag is None:
        return declared, [], "noch kein Versions-Tag"
    if is_ancestor("HEAD", tag):
        return None, [], f"{tag} enthält diesen Stand bereits"
    if not git("diff", "--name-only", tag, "HEAD", "--", *FIRMWARE_PATHS).strip():
        return None, [], f"seit {tag} keine Änderung an der Firmware"

    commits = commits_since(tag)
    version = declared if declared > released else bump(released, commits)
    return version, commits, f"Firmware seit {tag} geändert"


def notes_for(version, commits):
    groups = {"Neu": [], "Behoben": [], "Sonstiges": []}
    for subject, _ in commits:
        match = TITLE.match(subject)
        kind = match["type"] if match else ""
        text = re.sub(r"\s*\(#\d+\)$", "", match["text"] if match else subject)
        groups["Neu" if kind == "feat" else "Behoben" if kind == "fix" else "Sonstiges"].append(text)

    lines = [INTRO, "", f"### What is new in {dotted(version)}", ""]
    for heading, entries in groups.items():
        if entries:
            lines += [f"**{heading}**", ""] + [f"- {entry}" for entry in entries] + [""]
    return "\n".join(lines)


def apply(version, commits):
    INI.write_text(VERSION_LINE.sub(lambda m: m[1] + dotted(version), INI.read_text(), count=1))
    # Ein von Hand geschriebener Abschnitt für diese Version hat Vorrang.
    heading = rf"(?m)^### What is new in {re.escape(dotted(version))}(?![\d.])"
    if not re.search(heading, NOTES.read_text()):
        NOTES.write_text(notes_for(version, commits))


def main():
    version, commits, reason = plan()
    tag = f"v{dotted(version)}" if version else ""
    print(f"Release {tag}: {reason}" if version else f"Kein Release: {reason}")
    if version and "--apply" in sys.argv[1:]:
        apply(version, commits)
    output = os.environ.get("GITHUB_OUTPUT")
    if output:
        with open(output, "a") as handle:
            handle.write(f"release={'true' if version else 'false'}\ntag={tag}\n")


if __name__ == "__main__":
    main()
