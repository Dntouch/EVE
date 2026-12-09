# C.2: Erregende und hemmende Eingänge fallen nach der Querkantenmaske zusammen

Seed 2740322, Episode 8, wie 062/063. Unveränderte fünf Läufe aus
demselben Ausgangszustand. Neu ist nur die Beobachtung auf Q: pro
Empfänger und Feuerentscheidung ein Datensatz, mit Eingangskanten,
tatsächlich angewandten Gewichten, Membran vor dem Eingang und an
der Entscheidung, Schwelle und Refraktärstatus. Eligibility bestimmt
hier spätere Gewichtsänderungen, nicht den ausgewiesenen Impulsbeitrag.

| Arm | Relais 5 bei direktem Q-Eingang (3) | A: Eingänge auf Q | B: Eingänge auf Q |
| --- | --- | --- | --- |
| Natürlich und beide Scheinläufe | 0 + 1 = 1; feuert erst bei Eingang 43 | 6 (+2) und danach 9 (−1), getrennt; feuert | 7 (−1) und danach 8 (+2), getrennt; feuert |
| Maske 43 vor Q | 1 + 1 = 2; feuert schon bei Eingang 3 | 6 (+2) und 9 (−1) zusammen; 1, feuert nicht | 7 (−1) und 8 (+2) zusammen; 1, feuert nicht |
| Maske 8 vor Q | wie natürlich | wie natürlich | wie natürlich |

An beiden Motoren startet jede dieser Entscheidungen von Membran 0
und ohne Refraktärsperre. Schwelle ist 2. Die Eingänge liegen auch im
natürlichen Verlauf auf demselben simulierten Tick (132), aber nicht
in derselben empfängerbezogenen Verarbeitungsgruppe. Das für A
hemmende Signal ist Kante 9; für B ist es Kante 7. Im natürlichen Arm
feuert A auf +2, bevor −1 eintrifft; bei B wird das separate −1 am
Membranminimum 0 begrenzt, bevor +2 eintrifft. Die Maske 8 erhält
dieselben Entscheidungen mit verschobenen Ereignisindices. Die Maske
43 vereinigt jeweils +2 und −1, sodass netto 1 unter Schwelle bleibt.
Bei Relais 5 kommt 43 im maskierten Arm erst nach dem frühen
Q-Feuer an und erhöht seine Membran danach nur von 0 auf 1.

Damit ist der **unmittelbare** Grund für das ausbleibende Motorfeuer
in diesem Replay sichtbar. Die Messung belegt nicht separat, dass
genau der Restwert 1 am Relais 5 vor Q ausreicht, um die gesamte
Änderung hervorzurufen. Eine Gegenprobe kann in der maskierten Kopie
allein diesen Restwert vor Q auf 0 setzen und messen, ob sich die
getrennten Entscheidungen und die Antwort wiederherstellen lassen.
Kein Beleg für bessere Aufgabenbewertung, Lernen oder Übertragbarkeit.

## Reproduktion

CMake-Ziel `eve_research_c2_early_cross_relay`. Der optionale dritte
Kommandozeilenparameter schreibt die Tabelle:

```sh
./eve_research_c2_early_cross_relay --motor-inlet-control /path/to/scratch/pre-q.csv /path/to/scratch/q-decisions.csv \
  >/path/to/scratch/arms.csv 2>/path/to/scratch/events.csv
diff -u research/results/c2/fresh-q-input-batches/q-decisions.csv /path/to/scratch/q-decisions.csv
```

Zwei bitgleiche Läufe; Ausgaben zu 062/063 bleiben byte-identisch.
839 Kernprüfungen und 12 Strukturprüfungen bestanden.
