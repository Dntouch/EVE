# C.2: Ohne Restmembran wird der Treffervorteil größer

Alle 32 Endzustände aus 066 und 067 (16 Seeds, zwei Trainingspläne)
werden nach 0 und nach 256 reizfreien Ticks unabhängig geprüft.
Je Ausgangszustand wird in vier Kopien gemessen: unverändert,
Schein (alle Nichtnullwerte auf denselben Wert gesetzt), Nullsetzung
(nur diese Membranen auf 0) sowie Wiederherstellung ihrer Originalwerte
nach Nullsetzung. Jede Probe für Q oder R läuft in einer frischen Kopie
ohne Hilfsimpuls, Feedback, Wachstum oder Plastizitätsschreibungen.
Schein und Wiederherstellung haben jeweils identische
Vor-Probe-Fingerprints und Motorreaktionen wie der unbehandelte Arm.

| Behandlung | Archivplan | Ausgeglichen |
| --- | ---: | ---: |
| Unverändert / Schein | 6 / 32 | 14 / 32 |
| Restmembran auf 0 | 6 / 32 | 23 / 32 |
| Ursprungswerte wiederhergestellt | 6 / 32 | 14 / 32 |

Die Werte und die einzelnen Änderungen stimmen bei 0 und 256 Ticks
überein. Nach Nullsetzung im ausgeglichenen Arm werden **10**
Seed/Reiz-Paare neu richtig, **1** neu falsch. In einem weiteren
Paar verschwindet frühes Feuer, ohne dass eine richtige Antwort
entsteht. Im Archivarm wird je ein Paar neu richtig und neu falsch;
ein weiterer Fehlversuch ändert die Motorreaktion, bleibt aber
falsch. In allen veränderten Fällen wird eine einzige verbleibende
Membran von 1 an Relais 4 oder 5 auf 0 gesetzt.

**Schluss:** Restmembran beeinflusst einzelne Antworten kausal, erklärt
aber nicht den Vorteil des ausgeglichenen Plans. Die Nullsetzung macht
ihn in dieser Stichprobe größer. Die Wiederherstellung ist die
Gegenprobe, keine Annahme eines monotonen Dosis-Effekts bei diskreten
Schwellen. Die Netzwerke behalten lokale Ereignisverläufe,
Aktivitätszähler und sonstigen Trainingszustand. Die Messung belegt
deshalb nicht, dass Gewichte und Topologie allein ausreichen. Für
diese Frage braucht es eine frische Instanz mit exakt rekonstruierter
trainierter Topologie und Gewichten, verglichen mit dem ursprünglichen
Endzustand; dabei dürfen Neuronenschwellen oder die Reihenfolge der
Kanten nicht beiläufig verändert werden.

## Reproduktion

CMake-Ziel `eve_research_c2_balanced_explorer`. Zwei Läufe lieferten
byte-identische CSVs, 066 und 067 wurden unverändert reproduziert.
839 Kernprüfungen und 12 Strukturprüfungen bestanden.

```sh
./eve_research_c2_balanced_explorer /path/to/scratch/report --membrane-audit
diff -u research/results/c2/balanced-explorer-membrane/membrane-probes.csv /path/to/scratch/report/membrane-probes.csv
```
