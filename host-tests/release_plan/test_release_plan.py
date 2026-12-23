import os
import subprocess
import sys
import tempfile
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[2] / "scripts_local/release_plan.py"
# Ohne die Git-Umgebung und -Konfiguration des Aufrufers.
ENV = {k: v for k, v in os.environ.items() if not k.startswith("GIT_") and k != "GITHUB_OUTPUT"}
ENV.update(
    GIT_CONFIG_GLOBAL=os.devnull,
    GIT_CONFIG_NOSYSTEM="1",
    GIT_AUTHOR_NAME="t",
    GIT_AUTHOR_EMAIL="t@example.invalid",
    GIT_COMMITTER_NAME="t",
    GIT_COMMITTER_EMAIL="t@example.invalid",
)


def run(repo, *args):
    return subprocess.run(args, cwd=repo, env=ENV, check=True, capture_output=True, text=True).stdout


def commit(repo, path, message):
    target = repo / path
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(message + "\n" + (target.read_text() if target.exists() else ""))
    run(repo, "git", "add", "-A")
    run(repo, "git", "commit", "-qm", message)


def fresh(tmp, declared="1.2.3"):
    repo = Path(tempfile.mkdtemp(dir=tmp))
    run(repo, "git", "init", "-q")
    (repo / "platformio.ini").write_text(f"[crosspoint]\nversion = 1.5.0\n\n[crossplay]\n; x\nversion = {declared}\n")
    (repo / "docs").mkdir()
    (repo / "docs/release-notes.md").write_text("### What is new in 1.2.3\n")
    commit(repo, "src/main.cpp", "chore: Start")
    run(repo, "git", "tag", "v1.2.3")
    return repo


def plan(repo, *args):
    return run(repo, sys.executable, str(SCRIPT), *args).strip()


def expect(tmp, commits, expected, **kwargs):
    repo = fresh(tmp, **kwargs)
    for path, message in commits:
        commit(repo, path, message)
    got = plan(repo)
    assert got.startswith(expected), f"{commits}: erwartet {expected!r}, bekommen {got!r}"
    return repo


with tempfile.TemporaryDirectory() as tmp:
    expect(tmp, [], "Kein Release")
    expect(tmp, [("README.md", "docs: Text"), ("site/index.html", "feat: Seite")], "Kein Release")
    expect(tmp, [(".github/workflows/x.yml", "ci: Workflow"), ("lib/a/README.md", "docs: a")], "Kein Release")
    expect(tmp, [("src/main.cpp", "fix: Absturz")], "Release v1.2.4")
    expect(tmp, [("lib/a.cpp", "refactor(a): kürzer")], "Release v1.2.4")
    expect(tmp, [("src/a.cpp", "feat: Spiel"), ("src/b.cpp", "fix: b")], "Release v1.3.0")
    expect(tmp, [("src/a.cpp", "feat!: neues Format")], "Release v2.0.0")
    # Ein feat ohne Firmware-Änderung hebt die Nebenversion nicht.
    expect(tmp, [("site/index.html", "feat: Seite"), ("src/a.cpp", "fix: a")], "Release v1.2.4")
    expect(tmp, [("src/a.cpp", "fix: a")], "Release v1.4.0", declared="1.4.0")

    # Ein vorab gesetzter Tag (xkcd-pack, RC) zählt nicht als Version.
    repo = fresh(tmp)
    commit(repo, "src/a.cpp", "fix: a")
    run(repo, "git", "tag", "xkcd-pack")
    run(repo, "git", "tag", "v9.0.0-rc.1")
    assert plan(repo).startswith("Release v1.2.4")

    # Ein älterer Lauf darf nach einem neueren Release nichts mehr veröffentlichen.
    run(repo, "git", "tag", "v1.2.4")
    run(repo, "git", "checkout", "-q", "HEAD~1")
    assert plan(repo).startswith("Kein Release")

    repo = expect(tmp, [("src/a.cpp", "feat: Schach (#7)"), ("src/b.cpp", "fix: Stack (#8)")], "Release v1.3.0")
    plan(repo, "--apply")
    notes = (repo / "docs/release-notes.md").read_text()
    assert "### What is new in 1.3.0" in notes and "**Neu**\n\n- Schach\n" in notes and "- Stack\n" in notes, notes
    ini = (repo / "platformio.ini").read_text()
    assert "version = 1.5.0" in ini and "version = 1.3.0" in ini, ini

    # Handgeschriebene Notes für die Version bleiben stehen.
    repo = expect(tmp, [("src/a.cpp", "fix: a")], "Release v1.4.0", declared="1.4.0")
    (repo / "docs/release-notes.md").write_text("### What is new in 1.4.0\n\nvon Hand\n")
    plan(repo, "--apply")
    assert "von Hand" in (repo / "docs/release-notes.md").read_text()

print("release_plan: OK")
