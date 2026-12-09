# C.2: Frühes B am Motoreingang ausblenden erhält die Antwort auf Q

Gleicher Startzustand wie 062, Seed 2740322, nullbasierte Episode 8,
Aufgabe `mixed_A_B`, P→Q, Ziel A. Zusätzlich zur frühen Querkantenmaske
(43, Relais 4→5) zwei Arme am nachgelagerten B-Eingang (8, Relais 5→B):
Schein 2→2 und Maske 2→0, jeweils vor Q auf 2 gesetzt. Bewertungs-,
Explorations- und Lernregeln blieben unverändert.

| Arm | Vor Q | Auf Q ohne Exploration | Exploration | Feedback |
| --- | --- | --- | --- | --- |
| Natürlich, beide Schein-Eingriffe | A und B | A und B | nein | −1 |
| Früh nur Kante 43 maskiert | nur A | kein Motor | ja, A und B | −1 |
| Früh nur Kante 8 maskiert | nur A | A und B | nein | −1 |

Beide Schein-Eingriffe stimmen in Ereignis-Trace und Zustands-Fingerprint
mit dem natürlichen Lauf überein. Kante 8 hat im Archiv Gewicht **2**,
nicht 1. Mit Maske feuert Relais 5 vor Q weiterhin bei 344. Der
hemmende Impuls von Relais 5 auf A (Kante 9 bei 346) bleibt ebenfalls.
Kante 8 wird bei 347 weiterhin zugestellt, trägt aber effektiv 0 bei;
B feuert nicht. Die erfassten Vor-Q-Zustandsfelder von Relais 4, Relais 5
und Motor A sind identisch zum natürlichen Lauf, einschließlich Membran,
Erholung, Eingangsaktivität und lokaler Ereignisfolge. Das ist kein
vollständiger Vergleich aller internen Zustände. B unterscheidet sich
unter anderem in den Aktivitätszählern der Eingänge 7/8 und in der
Anzahl der Eligibility-Einträge (natürlich 1, hier 0).

Mit der Motormaske erreicht der Q-Impuls über Kante 43 Relais 5 bei
356 mit Gewicht 1 und Membran 1→2. Beide Motoren erreichen im
Antwortfenster Schwelle 2 und feuern ohne Exploration (A 362, B 367;
je einen Ereignisschritt früher als natürlich). Kante 8 steht bei Q
und am Episodenende auf 2. Die Bewertung bleibt wegen des frühen A
negativ; außerdem ist AB nicht die alleinige Zielantwort A.

**Schluss:** Das fehlende frühe B allein reicht in dieser Gegenprobe
nicht für den Q-Ausfall. Der Vergleich stützt eine Ursache im
unterschiedlichen Ablauf um Relais 5; er isoliert nicht, ob dessen
früher Reset, die Reihenfolge der späteren Impulse oder ein anderes
lokales Zustandsdetail entscheidend ist. Eine getrennte Auswertung der
gleichzeitigen Eingangsbündel in Q kann diese Möglichkeiten eingrenzen.
Ein Kausalnachweis für das einzelne Zustandsdetail wäre ein weiterer
Versuch, keine Folgerung allein aus 063.

## Reproduktion

Dasselbe CMake-Ziel wie 062, `eve_research_c2_early_cross_relay`. Ohne
Argumente stimmen beide CSV-Ausgaben exakt mit 062 überein. Für 063:

```sh
./eve_research_c2_early_cross_relay --motor-inlet-control /path/to/scratch/pre-q.csv \
  >/path/to/scratch/arms.csv 2>/path/to/scratch/events.csv
for file in arms events pre-q; do
  diff -u "research/results/c2/fresh-early-motor8-control/$file.csv" "/path/to/scratch/$file.csv"
done
```

Drei Dateien in zwei unabhängigen Läufen byte-identisch. 839
Kernprüfungen und 12 Strukturprüfungen bestanden.
