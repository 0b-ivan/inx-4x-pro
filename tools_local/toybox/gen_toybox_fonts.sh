#!/bin/bash
# Erzeugt die Spiele-Schriften in src/apps_local/ui/fonts/ aus Inter (OFL).
#
#   ./tools_local/toybox/gen_toybox_fonts.sh
#
# Die Dateinamen toybox_N sind Stufen, keine Punktgrößen: toybox_20 ist die
# Stufe, die früher Jersey 25 in 20 pt war. Inter läuft breiter, deshalb ist die
# Punktgröße je Stufe kleiner. Die Header sind eingecheckt; nach jeder Änderung
# die CutMetrics in ToyboxTokens.h nachziehen (das Skript gibt sie aus).
#
# 1 Bit, nie --2bit: GfxRenderer malt im Schwarzweiß-Pfad jedes angeschnittene
# Pixel voll, geglättete Kanten laufen zu.
set -euo pipefail
cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../.."

SRC=lib/EpdFont/builtinFonts/source/Inter
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
UNICODES="U+0020-007E,U+00A0-00FF,U+2013-2014,U+2018-201E,U+2022,U+2026,U+2039-203A,U+2190-2193,U+2212"
for style in Medium Bold; do
  pyftsubset "$SRC/Inter-$style.ttf" --unicodes="$UNICODES" --output-file="$WORK/Inter-$style.ttf"
done

# Stufe:Punktgröße:Schnitt
for cut in 10:8:Medium 14:11:Medium 20:15:Medium 30:22:Bold 44:33:Bold 64:47:Bold; do
  IFS=: read -r step size style <<<"$cut"
  out="src/apps_local/ui/fonts/toybox_${step}.h"
  font="$WORK/Inter-$style.ttf"
  # Die zwei großen Stufen zeigen nur Wörter in Großbuchstaben und Zahlen;
  # ohne Kleinbuchstaben sparen sie rund die Hälfte Flash.
  if [ "$step" = 44 ] || [ "$step" = 64 ]; then
    font="$WORK/Inter-caps.ttf"
    pyftsubset "$SRC/Inter-$style.ttf" \
      --unicodes="U+0020-005F,U+007C,U+00C4,U+00D6,U+00DC,U+2013-2014,U+2018-201E,U+2026" --output-file="$font"
  fi
  # Die kleinste Stufe zeigt auch fremde Texte (Namen), daher zusätzlich Latin Extended-A.
  if [ "$step" = 10 ]; then
    font="$WORK/Inter-ext.ttf"
    pyftsubset "$SRC/Inter-$style.ttf" --unicodes="$UNICODES,U+0100-017F,U+0300-036F,U+20AC" --output-file="$font"
  fi
  python3 lib/EpdFont/scripts/fontconvert.py "toybox_${step}" "$size" "$font" \
    --force-autohint 2>/dev/null | grep -v "extracted$" |
    sed "s| \* Command used: .*| * Command used: tools_local/toybox/gen_toybox_fonts.sh (Inter-$style ${size} pt, Teilmenge)|" >"$out"
  echo "toybox_$step geschrieben"
done
