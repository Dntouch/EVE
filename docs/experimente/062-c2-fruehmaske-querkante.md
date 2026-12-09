# C.2: Gewachsene Querkante 43 trägt das frühe B, aber nicht das frühe A

Basis: `b4f5218` nach PR #13. Seed 2740322, nullbasierte Episode 8,
Aufgabe `mixed_A_B`, Reize P→Q, Ziel A. Die ersten acht Episoden liefen
unverändert. Aus demselben Zustand wurden drei Kopien gestartet: natürlich,
Schein (1→1) und Maske (1→0 nur vor Q). Vor Q stand Kante 43 in allen
Kopien wieder auf 1. Lernregel, Bewertung und Exploration blieben unverändert.

| Arm | Vor Q | Auf Q ohne Exploration | Nach externem Explorationsimpuls | Feedback |
| --- | --- | --- | --- | --- |
| Natürlich | A und B | A und B | kein Impuls | −1 |
| Schein | A und B | A und B | kein Impuls | −1 |
| Frühmaske | nur A | kein Motor | A und B | −1 |

Natürlich und Schein haben identische Ereignis-Traces und
Zustands-Fingerprints. Der natürliche Lauf reproduziert die Archivindices.
Kante 43 (Relais 4→5) gehört nicht zur Anfangsstruktur. Sie stand vor P
natürlich auf 1, während und direkt nach Q in allen Armen auf 1 und am
Episodenende in allen Armen auf 0.

## Was die Messung eingrenzt

- **Frühes B:** Im natürlichen Verlauf hob Kante 43 bei Ereignis 340
  Relais 5 von Membranwert 1 auf 2. Relais 5 feuerte bei 344. Über
  Kante 8 (5→7, Gewicht 2) folgte der B-Eingang bei 347 und B bei 350.
  Mit Maske bleibt Relais 5 nach P bei 1; weder es noch B feuern vor Q.
- **Frühes A:** Kante 6 (4→6, Gewicht 2) löst A in beiden Verläufen bei
  Ereignis 341 aus; das Feuerereignis folgt bei 345 bzw. 344. Natürlich
  kommt der Impuls von Relais 5 an A über Kante 9 erst bei 346;
  er ist zudem hemmend (−1). Kante 43 ist für dieses frühe A nicht nötig.
- **Nach Q:** Trotz Wiederherstellung von Kante 43 bleibt die Antwort
  ohne Exploration aus. In der maskierten Kopie bringt der direkte
  Q-Eingang über Kante 3 Relais 5 von 1 auf 2 (349). Es feuert bei 351,
  bevor die wiederhergestellte Kante 43 bei 352 eintrifft (0→1).
  Die A- und B-Eingänge erreichen in dieser Phase in ihren jeweiligen
  gleichzeitigen Eingangsbündeln nur Membranwert 1 bei Schwelle 2,
  ohne Refraktärsperre. Erst der externe Explorationsimpuls führt zu
  A und B. Die geänderte Vorgeschichte reicht also bis in die Q-Phase;
  das genaue Bindeglied im Bündel wurde nicht separat manipuliert.

Das frühe A allein reicht weiterhin aus, damit der unveränderte Scorer
die Episode als falsch bewertet. Kante 43 ist in **diesem** Startzustand
für das frühe B nötig. Das zeigt weder eine gelernte Hemmung noch eine
Verbesserung der Aufgabe. Ein sinnvoller Gegenversuch wäre, nur den
nachgelagerten B-Eingang (Kante 8) vor Q zu maskieren und zu prüfen,
ob die Q-Antwort erhalten bleibt, wenn Relais 5 schon auf P feuern kann.

## Reproduktion

CMake-Ziel `eve_research_c2_early_cross_relay`; Lauf ohne Argumente,
Zusammenfassung auf stdout, Ereignisse auf stderr (Phase 0: P,
Phase 1: Q, Phase 2: Exploration). Zwei Läufe lieferten byte-identische
CSVs. 839 Kernprüfungen und 12 Strukturprüfungen bestanden.

```sh
g++ -O2 -DNDEBUG -std=c++17 -Iinclude -pthread \
  src/research_c2_early_cross_relay.cpp src/neural/network.cpp \
  src/brainstem/brainstem.cpp src/bios/runtime.cpp -o /path/to/scratch/c2-cross-relay
/path/to/scratch/c2-cross-relay >/path/to/scratch/arms.csv 2>/path/to/scratch/events.csv
diff -u research/results/c2/fresh-early-cross-relay/arms.csv /path/to/scratch/arms.csv
diff -u research/results/c2/fresh-early-cross-relay/events.csv /path/to/scratch/events.csv
```
