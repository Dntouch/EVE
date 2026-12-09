# C.2: Akutes Ausblenden von Kante 51 lässt das Frühfeuer unverändert

## EVEs Einwand zu 059

Episode 12 lief trotz vorhandener Kante 51 mit Gewicht 1 korrekt.
Das widerlegt, dass die bloße Anwesenheit der Kante das Frühfeuer
erzwingt. Episode 13 hat aber einen anderen zweiten Reiz, ein anderes
Ziel und einen anderen Startzustand. Die zwei Episoden unterscheiden
sich nicht bloß in der Kandidatenauswahl. Außerdem sind **14**, nicht
16, der 30 archivierten Paarungen inaktiv und nicht ausgewählt;
aus dieser Paarzählung folgt kein Fehlen von Frühfeuer.

Eine Sperre nur in der Spurauswahl testet, was später beim Feedback
geschrieben werden kann, nicht die akute Impulswirkung auf den Motor.
Die Intervention prüft deshalb die Wirkung des **Gewichts** in der
Frühphase und findet im identischen Episodenstart statt.

## Kontrolle und Ergebnis

Seed 2720320, nullbasierte Episode 13; Ursprung ist der reproduzierte
Zustand nach Episoden 0–12 aus [059](059-c2-erneute-auswahl-und-feedback.md).
Drei Kopien desselben Zustands: natürlich, Schein-Eingriff (Gewicht
unverändert 1), Frühmaske (1→0 vor dem ersten Reiz). Beide Eingriffe
setzen die Kante vor dem zweiten Reiz auf 1. Keine Änderung an Reizen,
Exploration, Laufzeitregeln oder Bewertung. Der natürliche Lauf
reproduziert die archivierten Ereignisnummern; die Schein-Kopie hat
identischen Laufzeit-Fingerprint und Ereignis-Trace.

In allen drei Armen:

- Kein Impuls über Kante 51 in der Frühphase. Der erste Eingang über
  sie ist Ereignis **585**, nach dem zweiten Reiz (580). Dass die Spur
  die Kante schon bei 570 enthält, belegt keinen aktuellen Impuls.
- Motor B feuert früh bei **576** und nach dem zweiten Reiz in der
  Explorationsphase bei **604**. Die Aufgabe bleibt falsch, die
  unveränderte Bewertung liefert −1, Gewicht 51 endet bei 0.

Auch der exportierte Ereignis-Trace und der finale Netz-Fingerprint
stimmen mit dem natürlichen Arm überein. Der **Laufzeit**-Fingerprint
der Frühmaske stimmt dagegen nicht überein. Er enthält Messzähler:
Die Frühmaske klassifiziert einen Kandidaten bei Gewicht 0 statt bei
positivem Gewicht (10/1 statt 11/0 neue Kandidaten). Keine Behauptung,
die Maske sei intern in jeder Hinsicht folgenlos.

**Aussagegrenze:** Für das Frühfeuer in dieser Episode ist das akute
Gewicht von Kante 51 vor dem zweiten Reiz nicht erforderlich.
Keine Aussage über ihre Rolle in vorangegangenen Episoden, die
Wirkung des späteren Eingangs, andere Kanten oder andere Seeds.
Der natürliche frühe Pfad führt im Archiv über Reiz P an Kante 1
zu Empfänger 5 (570/571), anschließend über Kante 8 zum Motor
(573/576). Das ist eine beobachtete Reihenfolge, keine Abtragung
dieses Pfads.

## Reproduktion

CMake-Ziel `eve_research_c2_early_edge_mask`; alternativ vom Repo aus:

```sh
g++ -O2 -DNDEBUG -std=c++17 -Iinclude -pthread \
  src/research_c2_early_edge_mask.cpp src/neural/network.cpp \
  src/brainstem/brainstem.cpp src/bios/runtime.cpp -o /path/to/scratch/c2-early
/path/to/scratch/c2-early | diff -u \
  research/results/c2/fresh-early-edge-mask/arms.csv -
```

Zwei identische CSV-Läufe mit direktem G++-Build. 839 Kernprüfungen
und 12 Strukturprüfungen bestanden; kein CMake-Lauf auf diesem Rechner.
