# C.2: 066-Treffervorteil bleibt nach reizfreier simulierter Pause bestehen

Die 32 Endzustände aus 066 (16 Seeds, je Archivplan und
ausgeglichener Plan) wurden deterministisch wiederholt. Pro Endzustand
sind vier **separate** Kopien für 0, 16, 64 und 256 zusätzliche Ticks
angelegt, nicht vier aufeinanderfolgende Tests. Keine zusätzlichen
Reize oder Feedback während der Wartezeit, Wachstum und
Plastizitätsschreibungen gesperrt. Die Runtime verarbeitet nur
bereits geplante fällige Ereignisse. Nach der Wartezeit werden Q
und R wiederum in getrennten Kopien ohne Hilfsimpuls und Feedback
einmal geprüft. Eine Kontrolle mit zusätzlichen Reizen oder Feedback
wäre ein anderes Training, keine reine Zeitkontrolle.

| Zusätzliche Ticks (eine Trainingsepisode: 16) | Archivplan | Ausgeglichen |
| --- | ---: | ---: |
| 0 | 6 / 32 | 14 / 32 |
| 16 | 6 / 32 | 14 / 32 |
| 64 | 6 / 32 | 14 / 32 |
| 256 | 6 / 32 | 14 / 32 |

Nicht nur die Summen, sondern alle frühen und späteren
Motorantworten blieben in jedem einzelnen Seed/Reiz-Paar gleich.
Kanten, Gewichte, Wirkung und Kantenschutz blieben während der Pause
identisch. Über die 16 Endzustände wurden bis Tick 16 bei Archivplan
32, im ausgeglichenen Arm 33 vorhandene Queue-Ereignisse abgearbeitet;
bei längeren Pausen kamen keine dazu. Die am Start leeren Eligibility-
und Kontextspeicher blieben leer. Die Zahl der Neuronen mit
Nichtnull-Membran (2 bzw. 8 über alle Endzustände), lokalen
Ereigniseinträge (818 bzw. 825) und aktiven Synapsen (94 bzw. 103)
blieb konstant. Kein Refraktärzähler war aktiv.

**Grenze:** Der Unterschied übersteht eine reizfreie Pause unter
dieser Runtime-Konfiguration. Die Pause beseitigt die verbleibenden
Zustandsanteile nicht automatisch; insbesondere ist die Erholung
eingangsabhängig. Das Ergebnis belegt deshalb noch keine reine
Speicherung in Gewichten oder neuer Topologie. Ein separater
Schein-/Nullsetzungsversuch für Membranpotentiale kann prüfen, ob
verbleibende Ladung am Unterschied beteiligt ist; er würde andere
kurzlebige Zustandsfelder noch nicht ausschließen.

## Reproduktion

CMake-Ziel `eve_research_c2_balanced_explorer`. Zwei Läufe lieferten
byte-identische CSVs. Trainings-, Probe- und Struktur-CSV aus 066
sind unverändert. Die Null-Tick-Kopien stimmen einzeln mit allen
066-Endproben überein. 839 Kernprüfungen und 12 Strukturprüfungen
bestanden.

```sh
./eve_research_c2_balanced_explorer /path/to/scratch/report --idle-audit
diff -u research/results/c2/balanced-explorer-idle/idle-probes.csv /path/to/scratch/report/idle-probes.csv
```
