# C.2: Die Schlussreihenfolge wirkt auf zwei verschiedenen Wegen

64 Seeds und beide Explorationspläne aus 072/073. Je Seed und Plan
werden die ersten 14 Episoden einmal identisch ausgeführt. Aus dem
geprüften gemeinsamen Checkpoint verzweigen Q,R und R,Q mit
unveränderter A/B-Zuteilung **je Reizvorkommen**. Jedes Paar läuft
natürlich, mit blockierten Gewichtsschreibungen (Feedback läuft
weiter) und mit blockierten Gewichtsschreibungen ohne Feedback.
Wachstum und interne Exploration sind ausgeschaltet. Proben am Ende
testen Q und R unabhängig mit und ohne Restmembran, jeweils ohne
Feedback, externe Exploration oder Schreiben.

## Endpunkte

| Schluss-Paar | Behandlung | Mit Restmembran, Archiv / ausgeglichen | Membran 0, Archiv / ausgeglichen |
| --- | --- | ---: | ---: |
| Q,R | Natürlich | 32 / 72 | 32 / 91 |
| R,Q | Natürlich | 0 / 76 | 64 / 70 |
| Q,R | Schreiben gesperrt | 32 / 37 | 32 / 57 |
| R,Q | Schreiben gesperrt | 32 / 57 | 32 / 57 |
| Q,R | Schreiben gesperrt, kein Feedback | 32 / 37 | 32 / 57 |
| R,Q | Schreiben gesperrt, kein Feedback | 32 / 57 | 32 / 57 |

Alle Zahlen sind Treffer von je 128 Proben pro Plan. Die natürlichen
Arme reproduzieren 073 in jedem Seed/Reiz-Fall. Es gab natürlich 552
positive und 318 negative Gewichtsschreibungen; der Einfrierarm
unterdrückte 953 Schreibversuche und änderte kein Gewicht gegenüber
dem Checkpoint. In diesem Arm sind bei Membran 0 **alle einzelnen**
Motorantworten unter Q,R und R,Q gleich. Mit Restmembran unterscheiden
sich unter dem ausgeglichenen Plan 55 von 128 frühen/späten
Motorreaktionen; die Zahl korrekter Proben verschiebt sich um 20.
Ohne Feedback ergeben sich in der Schreibsperre genau dieselben
einzelnen Probeantworten wie mit Feedback.

**Schluss:** Der Schluss-Paar-Effekt besteht ohne Gewichtsschreiben
nur, solange Restmembran erhalten bleibt. Der gemessene Effekt bei
Membran 0 benötigt dagegen die erlaubten Gewichtsschreibungen in
diesen zwei Episoden. Das weist nicht aus, welche einzelne Kante
maßgeblich war, und erklärt nicht den Wechsel aller Paare in 073.
Die Reihenfolgeproben dieses Blocks sind damit abgeschlossen.

## Reproduktion

CMake-Ziel `eve_research_c2_final_pair`. Zwei Läufe lieferten
byte-identische Dateien. 839 Kernprüfungen und 12 Strukturprüfungen
bestanden.

```sh
./eve_research_c2_final_pair /path/to/scratch/report
diff -u research/results/c2/balanced-explorer-final-pair/final-pair.csv /path/to/scratch/report/final-pair.csv
diff -u research/results/c2/balanced-explorer-final-pair/probes.csv /path/to/scratch/report/probes.csv
python3 scripts/check-c2-final-pair.py
```
