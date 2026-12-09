# C.2: Strukturprüfung in 16 neuen Seeds

049 prüfte 38 archivierte Zustände, fand aber keine zusätzlichen
geeigneten 2/1-Paare. Für diese neue, vorab begrenzte Stichprobe
werden genau 16 Seeds verwendet: zwei feste Aufgaben (Indizes 2 und 4),
normale und inverse Belegung, vier Seeds je Kombination, 32 Neuronen.
Der Offset 2.000.000 setzt die Seeds außerhalb der bisherigen
C.1-Seed-Bereiche. Seedliste und Parameter sind im Manifest enthalten.
Keine Erweiterung bei null Treffern. Diese Stichprobe erlaubt keine
zuverlässige Prävalenzschätzung und ist auf kleine Netze beschränkt.

Für jeden erreichten W1-Checkpoint 128 werden beide möglichen Empfänger
anhand von zwei exzitatorischen Eingängen mit Gewichten 2 und 1 rein
strukturell geprüft. Das Screening bewertet keine Motorreaktion auf
die Maskierung. Zustände ohne den vorausgesetzten W1-Checkpoint und
erreichte, aber strukturell ungeeignete Empfänger werden getrennt
gezählt. Normale Trainingserfahrung bleibt unverändert.

EVEs Einwände zur festen Stichprobengröße und zur Trennung von
Screening und Motorprobe sind übernommen. Eine 1/2-Konstellation ist
dagegen keine sichere Negativkontrolle: Der zweite Eingang kann mit
Gewicht 2 die Schwelle erreichen und seine Maske kann deswegen
legitim wirken. Bei vorhandenen Treffern wird der eigentliche
Motorvergleich nur auf den vorab strukturell ausgewählten Paaren
durchgeführt, mit Spurvergleich gegen einen unveränderten Sham.
Eine echte No-op-Kontrolle kann denselben Eingriff auf einem
bereits gewichtslosen Eingang prüfen, ohne eine Aussage über
potenziell wirksame umgekehrte Konstellationen vorwegzunehmen.

## Reproduktion des Screenings

```sh
cmake -S . -B /pfad/auf/ssd/build -DCMAKE_BUILD_TYPE=Release
cmake --build /pfad/auf/ssd/build --target eve_research_stage_c1 -j 4
/pfad/auf/ssd/build/eve_research_stage_c1 /pfad/auf/ssd/results 4 confirmation 2 5 0 \
  fresh-motor-screen research/results/c2/fresh-cohort/seeds.txt
```

## Ergebnis

Alle 16 vorab festgelegten Seeds sind ausgeführt. Insgesamt wuchsen
215 neue Kanten. Bei keinem Seed blieb zum Ende der ersten 16
Erfahrungen eine neue Kante mit dem für die Auswahl nötigen Gewicht
von mindestens 2. Daher erreichte **kein Seed den vorgesehenen
W1-Checkpoint**; es gab **null auf Eignung prüfbare W1-Paare**.
Es wäre irreführend, davon „0/32 geeignete Paare“ abzuleiten:
32 Kandidaten wurden nicht am Checkpoint beobachtet. Zudem wurden
keine neuen Motor- oder Negativkontrollen durchgeführt. Über die
Wirkung der Maske außerhalb von 048 sagt 050 deshalb nichts aus.

Der Lauf wurde wie vorab festgelegt nicht verlängert. Wenn wir die
Timing-Mechanik unabhängig prüfen wollen, wäre ein getrennt deklarierter
Kontrollversuch auf synthetisch festgelegten Zustandskopien sinnvoll.
Er kann Eignung garantieren, beantwortet aber nicht, wie häufig EVE
solche Zustände durch eigenes Lernen bildet. Diese Fragen bleiben getrennt.

Die registrierten Kanten, die vollständige Seedabdeckung und die
leere Checkpoint-Tabelle sind in `research/results/c2/fresh-cohort/`
publiziert. Die maschinelle Auswertung lässt sich prüfen mit:

```sh
d=research/results/c2/fresh-cohort
python3 scripts/check-c2-fresh-motor-screen.py "$d" "$d/manifest.csv"
```

Alle 839 Kerntests und 12 Strukturprüfungen bestanden.
