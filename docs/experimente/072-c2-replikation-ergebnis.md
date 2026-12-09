# C.2: Treffervorteil repliziert auf 64 vorab festgelegten Seeds

Protokoll, Seed-Liste und Auswertungsregeln wurden vor Ausführung
in Commit `65ae4fb` veröffentlicht. SHA-256 der Seed-Liste:
`7a49f840b1905d93df4fe319d82ae465db9409d8ce12b5e425bbd0eec692dbe1`. Die 64 Seeds wurden im bis dahin versionierten
Quellcode- und Ergebnisbestand nicht gefunden. Getestet wurden bei
denselben Aufgaben und 16 Trainingsepisoden ausschließlich die
Pläne aus 071 ohne Wachstum und interne Exploration.

## Primärer Endpunkt

Bei Membran 0 nach Episode 16 erzielte der Archivplan **32/128**,
der ausgeglichene Plan **91/128** Treffer. Gepaarte Differenz
**+46,1 Prozentpunkte**; vorab definiertes stratifiziertes
Seed-Bootstrap-Intervall **+35,9 bis +55,5 Prozentpunkte**.

| Aufgabe | Zuordnung | Q: neu richtig / neu falsch | R: neu richtig / neu falsch |
| --- | --- | ---: | ---: |
| P_to_Q_or_R | normal | 13 / 0 | 5 / 2 |
| P_to_Q_or_R | invers | 12 / 0 | 4 / 3 |
| mixed_A_B | normal | 13 / 0 | 4 / 2 |
| mixed_A_B | invers | 13 / 0 | 4 / 2 |

Alle acht Zellen weisen einen Nettogewinn auf. Damit sind die
festgelegten Replikationskriterien erfüllt. Q trägt jedoch **51 von
59** Nettotreffern, R nur acht; eine gleich starke Wirkung auf
beide Reize folgt daraus nicht. Proben am Trainingsende ohne
Nullsetzen der Membran ergeben als sekundäres Ergebnis 32/128
gegen 72/128 Treffer; die Vorabprobe liegt in beiden Plänen bei
0/128. Das ist eine neue Seed-Kohorte, keine Replikation auf neuen
Aufgaben und kein Nachweis über andere Lernregeln oder Wachstum.

## Reproduktion

CMake-Ziel `eve_research_c2_growth_training`. Zwei Holdout-Läufe
lieferten byte-identische CSVs. Ohne Holdout-Option reproduziert
dasselbe Programm 071 byte-genau. 839 Kernprüfungen und 12
Strukturprüfungen bestanden.

```sh
./eve_research_c2_growth_training /path/to/scratch/report --holdout
diff -u research/results/c2/balanced-explorer-holdout/training.csv /path/to/scratch/report/training.csv
diff -u research/results/c2/balanced-explorer-holdout/probes.csv /path/to/scratch/report/probes.csv
python3 scripts/check-c2-growth-holdout.py /path/to/scratch/report
```
