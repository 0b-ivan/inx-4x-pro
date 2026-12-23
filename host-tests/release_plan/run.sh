#!/bin/bash
# Wann ein Merge auf main ein Release erzeugt und welche Version es bekommt.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
python3 "$HERE/test_release_plan.py"
