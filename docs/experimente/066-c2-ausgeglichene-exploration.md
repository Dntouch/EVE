# C.2: Ausgeglichene Explorationsseite verbessert die selbstständige Antwort in der Stichprobe

## Versuch

16 archivierte Seeds aus 050–059, dieselben Startzustände, je 16
Trainingsepisoden; pro Seed zwei Läufe. Der Archivarm behält
`(seed + episode) & 1`. Im neuen Arm erhält jeder Reiz für jeweils
zwei aufeinanderfolgende Vorkommen A und B genau einmal angeboten.
Die Reihenfolge entscheidet ein separater deterministischer
Zufallsgenerator ohne Zugriff auf das Ziel. Der Impuls wird weiterhin
nur zugestellt, wenn nach dem zweiten Reiz kein Motor feuert. Außer
dem Plan bleiben Schaltkreis, Bewertung und Lernregeln identisch.

Nach 0, 8 und 16 Trainingsepisoden wird jeder der beiden Reize separat
in einer frischen Kopie geprüft: externer Explorationsimpuls und
Feedback aus, Strukturwachstum und Plastizitätsschreibungen gesperrt.
Die Kopien verändern den Trainingszustand nicht. Der Archivarm wurde
für alle 256 Episoden auf frühe/späte Motoren, Exploration und Bewertung
gegen den ursprünglichen Trace geprüft; die Strukturzahlen stimmen pro
Seed mit dem Archiv überein.

## Ergebnis

| Messung | Archivplan | Ausgeglichen |
| --- | ---: | ---: |
| Ausgelöste Explorationsimpulse (davon auf Zielseite) | 183 (55) | 118 (64) |
| Korrekte Trainingsepisoden, inkl. Hilfe | 82 / 256 | 134 / 256 |
| Davon korrekt ohne externen Impuls | 41 | 83 |
| Selbstständige Treffer je 32 Proben, nach 0 / 8 / 16 Episoden | 0 / 7 / 6 | 0 / 8 / 14 |
| Neue Kanten | 215 | 206 |
| Neue Kanten mit Gewicht ≥1 / ≥2 am Ende mindestens einer Episode | 8 / 0 | 7 / 0 |

Nach 16 Episoden sind im Paarvergleich 10 Seed/Reiz-Paare neu richtig,
2 neu falsch, 4 unverändert richtig und 16 unverändert falsch.
Für die acht Seeds mit stets falsch gerichtetem Archivimpuls steigen
die Probe-Treffer von 0 auf 6 von 16, für die übrigen von 6 auf 8
von 16. Die Zustellung ist bedingt; gleiche Zuteilung heißt nicht
gleiche Zahl tatsächlicher Impulse. Bis Episode 8 ist der Unterschied
klein (7 vs. 8 Treffer), im Endpunkt deutlicher.

Der Planwechsel erklärt den Unterschied zwischen diesen gepaarten
Läufen, nicht den neuronalen Speicherort. Die Proben starten direkt
am jeweiligen Trainingsstand und unterscheiden noch nicht flüchtigen
Zustand von haltbarer Änderung. Mehr selbstständige Treffer bedeuten
hier nicht mehr gewachsene oder verstärkte Kanten. Kein Nachweis einer
allgemeinen Leistungssteigerung, einer Gewichtsschwelle über 1 oder
von Lernfortschritt auf unabhängigen Seeds. Es sind 16 gepaarte
Seeds; die beiden Reize pro Seed sind keine unabhängigen Stichproben.

## Reproduktion

CMake-Ziel `eve_research_c2_balanced_explorer`. Zwei Läufe lieferten
byte-identische Trainings-, Probe- und Struktur-CSV. 839 Kernprüfungen
und 12 Strukturprüfungen bestanden.

```sh
./eve_research_c2_balanced_explorer /path/to/scratch/report
diff -r research/results/c2/balanced-explorer-schedule /path/to/scratch/report
python3 scripts/check-c2-balanced-explorer.py
```
