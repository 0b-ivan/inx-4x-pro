# Querverweise zwischen Büchern (Prototyp)

Prüft, ob automatisch berechnete Querverweise zwischen deinen Büchern etwas
taugen, bevor dafür Firmware entsteht.

```sh
./start.sh ~/Documents/wissen-test
open verweise.html
```

Der erste Lauf installiert `sentence-transformers` in `.venv/` und lädt das
Modell `intfloat/multilingual-e5-small` von Hugging Face. Die Bücher werden nur
gelesen und verlassen den Rechner nicht.

Ohne Installation, aber nur innerhalb einer Sprache:

```sh
python3 verweise.py ~/Documents/wissen-test --verfahren woerter
```

Die Seite zeigt 20 zufällige Verweise zum Bewerten und die Begriffe, die in
mehreren Büchern vorkommen. Ziel sind mindestens 14 nützliche Verweise.

Liefert „modell“ zu viele oder zu wenige Verweise, die Schwelle mit
`--mindestwert` verschieben (Standard 0.86).

Test: `python3 test_verweise.py`
