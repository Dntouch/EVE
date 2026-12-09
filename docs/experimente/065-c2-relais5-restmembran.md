# C.2: Ein einzelner Restwert am Relais erklärt in dieser Kopie den Q-Ausfall

Seed 2740322, Episode 8, wie 062–064. Zwei zusätzliche Kopien
durchlaufen wie der Arm `mask_phase0` P mit maskierter Kante 43.
Vor Q wird die Kante wiederhergestellt (Gewicht 1). Danach ändert
der experimentelle Membran-Setter bei Relais 5 ausschließlich
den Restwert: Schein 1→1 oder Wiederherstellung 1→0. Alle
Lernregeln, der Aufgabenbewerter und die Explorationslogik
bleiben unverändert.

Der Vor-Q-Fingerprint stimmt vor dem Setter mit der Referenzmaske
überein. Das Zurücksetzen des Werts auf 1 in einer Prüfkopie stellt
diesen Fingerprint wieder her. Der Scheinarm hat denselben
vollständigen Ereignis-Trace und End-Fingerprint wie die Referenzmaske.

| Arm | Frühe Motoren | Relais 5 auf Kante 3 | Relais 5 auf Kante 43 | Motoren auf Q | Exploration |
| --- | --- | --- | --- | --- | --- |
| Maske 43 und Schein 1→1 | A | feuert (1+1=2) | feuert nicht (0+1=1) | keine | ja |
| Maske 43 und Restwert 1→0 | A | feuert nicht (0+1=1) | feuert (1+1=2) | A und B | nein |

Nach 1→0 bleiben die erregenden und hemmenden Eingänge wie in der
natürlichen Kopie wieder getrennt: bei A Kante 6 (+2) und danach 9
(−1), bei B Kante 7 (−1) und danach 8 (+2). Bei jedem der beiden
Motoren erreicht der erregende Eingang wieder allein Schwelle 2.
Frühes A bleibt unverändert. Feedback ist in beiden Armen −1.

Wiederherstellung durch Änderung dieses einen Werts **stützt** seine
kausale Rolle: In diesem maskierten Startzustand reicht sie aus,
um die selbstständige Q-Antwort wiederherzustellen. Das belegt
weder eine korrekte Zielantwort (nur A) noch gelernte Hemmung,
eine Umkehrmanipulation in der natürlichen Kopie oder
Übertragbarkeit auf andere Seeds.

## Reproduktion

CMake-Ziel `eve_research_c2_early_cross_relay`. Optionen der Vorläufe
reproduzieren 062–064 byte-genau. Der neue Lauf:

```sh
./eve_research_c2_early_cross_relay --motor-inlet-control /path/to/scratch/pre-q.csv /path/to/scratch/q-decisions.csv --relay5-rescue \
  >/path/to/scratch/arms.csv 2>/path/to/scratch/events.csv
for file in arms events pre-q q-decisions; do
  diff -u "research/results/c2/fresh-relay5-membrane-rescue/$file.csv" "/path/to/scratch/$file.csv"
done
```

Vier CSVs in zwei Läufen identisch. 839 Kernprüfungen und 12
Strukturprüfungen bestanden.
