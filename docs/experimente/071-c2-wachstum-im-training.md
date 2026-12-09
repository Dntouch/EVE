# C.2: Der Vorteil des Explorationsplans braucht in dieser Kohorte kein Wachstum

## Versuchsaufbau

Pro Seed aus 066 starten acht Kopien desselben Anfangsnetzes:
Archivplan versus ausgeglichener externer Explorationsplan,
Strukturwachstum an/aus, interne autonome Exploration an/aus. Die
externe A/B-Zuteilung ist je Seed, Plan und Episode in allen vier
Wachstums-/Autonomiearmen identisch. Ob der Impuls wirklich zugestellt
wird, hängt weiterhin von der natürlichen Antwort ab. Je 16 Seeds
und 16 Trainingsepisoden. Die eingefrorenen Q/R-Proben laufen nach
0/8/16 Episoden ohne externe oder interne Explorationsimpulse,
Feedback, weitere Wachstumsschritte und Plastizitätsschreibungen.
Getrennte Kopien mit und ohne Restmembran.

Die Runtime verwendet getrennte Zufallszustände für neuronale
Verarbeitung, Wachstum und autonome Exploration. Wachstum kann
trotzdem die **Nutzung** des Explorationsstroms verändern:
Kantenanzahl und unverbundene Kandidaten gehen in die Auswahl ein.
Wir protokollieren die Anzahl der internen Aktivierungen je
Episode, aber nicht die exakten Kandidatenlisten oder Zielneuronen.
Die zusätzliche trainierte Vergleichszelle mit ausgeschalteter
interner Exploration prüft den Effekt ohne dieses Signal.

## Ergebnisse nach 16 Episoden (je 32 Seed/Reiz-Proben)

| Externer Plan | Wachstum | Intern autonom | Unveränderter Endzustand | Membran 0 | Neue Kanten |
| --- | --- | --- | ---: | ---: | ---: |
| Archiv | aus | aus | 8 | 8 | 0 |
| Archiv | aus | an | 8 | 8 | 0 |
| Archiv | an | aus | 4 | 8 | 75 |
| Archiv | an | an | 6 | 6 | 215 |
| Ausgeglichen | aus | aus | 14 | 24 | 0 |
| Ausgeglichen | aus | an | 14 | 24 | 0 |
| Ausgeglichen | an | aus | 16 | 22 | 85 |
| Ausgeglichen | an | an | 14 | 23 | 206 |

Ohne Wachstum sind die einzelnen Antworten an allen drei
Messpunkten mit und ohne interne Exploration identisch, sowohl
mit als auch ohne Restmembran. Mit Wachstum unterscheiden sie sich
zwischen den Autonomiearmen. In den aktiven Armen werden über alle
16 Seeds 128 interne Aktivierungen ausgelöst, deren Zahl pro
Seed/Episode vom Wachstumsschalter nicht abweicht. Gleiche
Aktivierungszahl impliziert keine gleichen Zielneuronen.

**Schluss:** Der ausgeglichene Plan hebt in dieser Stichprobe die
Proben ohne Restmembran auch ohne Wachstum und ohne interne
Exploration von 8 auf 24 Treffer. Wachstum ist dafür hier nicht
erforderlich. Es verändert einzelne Antworten, und die Unterschiede
sind je nach gemessener Variante nicht durchweg in dieselbe Richtung.
Das ist kein Beleg dafür, Wachstum generell abzuschalten, und kein
Ersatz für eine Replikation auf neuen Seeds.

## Reproduktion

CMake-Ziel `eve_research_c2_growth_training`. Zwei Läufe lieferten
byte-identische Dateien. Der Kontrollarm (Wachstum und interne
Exploration an) reproduziert 066 und die 068-Endproben ohne
Restmembran einzeln; der Checker prüft auch die identische externe
Zuteilung in allen Vergleichsarmen. 839 Kernprüfungen und 12
Strukturprüfungen bestanden.

```sh
./eve_research_c2_growth_training /path/to/scratch/report
diff -r research/results/c2/balanced-explorer-growth-training /path/to/scratch/report
python3 scripts/check-c2-growth-training.py
```
