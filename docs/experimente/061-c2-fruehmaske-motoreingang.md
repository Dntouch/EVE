# C.2: Akute Frühmaske erhält die selbstständige Antwort in einem Archivfall

Basis: nach PR #13 integrierter Stand `4e4a772`. Seed 2720322,
nullbasierte Episode 10, Reize P→Q, Ziel A. Zustand durch die zehn
vorangegangenen, unveränderten Episoden reproduziert. Nur in getrennten
Kopien getestet; keine Änderung an der Lernregel oder an der Runtime.

## Versuch

Kante 6 führt von Empfänger/Relais 4 zum Motor A (Neuron 6). Anfangsgewicht
2, Feuerschwelle 2. Natürlicher Lauf, Schein-Eingriff (2→2), Frühmaske
(2→0). Bei beiden Eingriffen wird das tatsächliche Ausgangsgewicht vor
Q wiederhergestellt. Keine erzwungene Motorantwort, keine vorgegebene
Feedback-Polarität. Der natürliche Lauf reproduziert die Archivindices;
die Schein-Kopie hat identischen Ereignis-Trace und Zustands-Fingerprint.

| Arm | Vor Q | Antwort ab Q ohne Exploration | Externer Explorationsimpuls | Natürliche Bewertung |
| --- | --- | --- | --- | --- |
| Natürlich | A (434) | A (445) | nein | falsch, −1 |
| Schein | A (434) | A (445) | nein | falsch, −1 |
| Frühmaske | kein Motor | A (444) | nein | korrekt, +1 |

Kontrolle am Eingang: natürlich und Schein bei 431 und 442 je Gewicht 2,
Membran 0→2 (bis zur Feuerentscheidung), Refraktärzähler 0. Unter Maske
bei 431 Gewicht 0, Membran 0→0 und kein Feuer. Nach Wiederherstellung
am verschobenen Ereignis 441 wieder Gewicht 2, Membran 0→2, Refraktärzähler
0 und Feuer. Die Ereignisnummern verschieben sich, weil das frühe
Motorfeuer entfällt. Kante 6 endet in allen Armen bei Gewicht 2.

Nur für diese Kopien zeigte die Maskierung, dass der unmittelbare
Motor-Eingang in der Frühphase für das frühe A nötig war und dass das
spätere selbstständige A ohne diesen frühen Impuls erhalten blieb. Das
positive Feedback entsteht aus der unveränderten Aufgabenbewertung.
Kein Nachweis einer von EVE gelernten Sperre, keiner generellen
Verbesserung und keiner Ursache für zusätzliche frühe Motorfeuer.

## Reproduktion

CMake-Ziel `eve_research_c2_early_motor_inlet`; hier direkt mit G++ gebaut.
Zwei Läufe lieferten identische CSVs. 839 Kernprüfungen und 12
Strukturprüfungen bestanden.

```sh
g++ -O2 -DNDEBUG -std=c++17 -Iinclude -pthread \
  src/research_c2_early_motor_inlet.cpp src/neural/network.cpp \
  src/brainstem/brainstem.cpp src/bios/runtime.cpp -o /path/to/scratch/c2-inlet
/path/to/scratch/c2-inlet >/path/to/scratch/arms.csv 2>/path/to/scratch/inlets.csv
diff -u research/results/c2/fresh-early-motor-inlet/arms.csv /path/to/scratch/arms.csv
diff -u research/results/c2/fresh-early-motor-inlet/inlets.csv /path/to/scratch/inlets.csv
```
