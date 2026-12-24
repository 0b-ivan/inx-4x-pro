#!/usr/bin/env python3
"""Nightly-Vorabversionen für Pull Requests, ladbar über das OTA-Menü am Gerät.

  nightly.py plan --run 412 --pr 74   Version für diesen Lauf in platformio.ini
                                      schreiben (nicht committen)
  nightly.py prune < tags             alte Nightly-Tags ausgeben, die weg können

`plan` erwartet den Merge-Commit eines Pull Requests als HEAD und schreibt
`release=` und `tag=` nach $GITHUB_OUTPUT.
"""

import argparse
import os
import re
import sys

from release_plan import FIRMWARE_PATHS, INI, VERSION_LINE, dotted, git, latest_tag

# Zusätzlich zur Firmware, damit Änderungen am Nightly-Weg selbst ein Nightly
# erzeugen und so am Gerät prüfbar sind.
NIGHTLY_PATHS = ["scripts_local/nightly.py", ".github/workflows/crossplay-ci.yml"]
NIGHTLY_TAG = re.compile(r"v\d+\.\d+\.\d+-nightly\.(\d+)\.pr\d+")
# So viele bleiben. Der Stable-Kanal am Gerät liest nur die ersten 30 Releases,
# unbegrenzt viele Nightlies würden die stabilen daraus verdrängen.
KEEP = 5


def version_for(run, pr):
    declared = tuple(map(int, VERSION_LINE.search(INI.read_text())[2].split(".")))
    released, _ = latest_tag()
    # Höher als das letzte Release, damit das Gerät das Nightly oben einsortiert.
    if released and declared <= released:
        declared = (released[0], released[1], released[2] + 1)
    return f"{dotted(declared)}-nightly.{run}.pr{pr}"


def plan(run, pr):
    tag = ""
    if git("diff", "--name-only", "HEAD^1", "HEAD", "--", *FIRMWARE_PATHS, *NIGHTLY_PATHS).strip():
        version = version_for(run, pr)
        INI.write_text(VERSION_LINE.sub(lambda m: m[1] + version, INI.read_text(), count=1))
        tag = f"v{version}"
    print(f"Nightly {tag}" if tag else "Kein Nightly: keine Änderung an der Firmware")
    output = os.environ.get("GITHUB_OUTPUT")
    if output:
        with open(output, "a") as handle:
            handle.write(f"release={'true' if tag else 'false'}\ntag={tag}\n")


def stale(tags, keep=KEEP):
    """Alles außer den `keep` neuesten Nightlies. Andere Tags bleiben unberührt."""
    found = [(int(match[1]), tag) for tag in tags if (match := NIGHTLY_TAG.fullmatch(tag))]
    return [tag for _, tag in sorted(found, reverse=True)[keep:]]


def main():
    parser = argparse.ArgumentParser()
    commands = parser.add_subparsers(dest="command", required=True)
    planner = commands.add_parser("plan")
    planner.add_argument("--run", type=int, required=True)
    planner.add_argument("--pr", type=int, required=True)
    commands.add_parser("prune")
    args = parser.parse_args()

    if args.command == "plan":
        plan(args.run, args.pr)
    else:
        print("\n".join(stale(sys.stdin.read().split())))


if __name__ == "__main__":
    main()
