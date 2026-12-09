# C.2: Motorzeitpunkt außerhalb der sechs bekannten Fälle

EVEs Review von 048 regte vorab festgelegte Kontrollen und eine getrennte
Wertung von Timing und Korrektheit an. Die sechs bekannten Fälle bleiben
Positivkontrollen für die Mechanik. Die übrigen Fälle wurden nicht nach
ihrem neuen Ausgang ausgewählt: Der Versuch umfasst alle 38 Zustände des
bereits vorhandenen 046-Seed-Manifests, am W1-Checkpoint 128. Das ist eine
vollständige Prüfung innerhalb einer bestehenden, ihrerseits selektierten
Kohorte, keine zufällige Populationsstichprobe oder frische Holdout-Studie.

## Auswertungsregeln

- Für jeden Seed werden beide Entscheidungsneuronen betrachtet. Definiere
  die beiden Eingänge über die tatsächliche Abfolge der zwei Sensorreize.
  Prüfe nur explizite exzitatorische Kanten mit Gewichten 2 und 1; alle
  anderen Kombinationen sind nicht für diese Hypothese geeignet und
  bleiben im Nenner der erfassten Zustände sichtbar.
- Arme: unverändert (2), erster Eingang abgeschwächt (1), Sham dieser
  Abschwächung mit unverändertem zweitem Eingang, Maskierung des zweiten
  Eingangs nur in der Antwortphase. Die Sham-Spur und der resultierende
  Zustandsfingerabdruck müssen exakt mit dem Gewicht-1-Arm übereinstimmen.
  Das maskierte Gewicht muss als 0 am Impuls beobachtet werden. Fälle ohne
  eindeutig gelieferten Einzelimpuls separat erfassen, nicht als
  widerlegte Timing-Hypothese oder Nullwirkung zählen.
- Prüfe getrennt, ob der Sham nach Reiz 2 genau einen Motor auslöst,
  die Maskierung dieses Feuer entfernt und danach beide Motoren in der
  Exploration feuern. Zähle Änderungen von Timing und gewerteter
  Korrektheit getrennt. Korrektheit kommt unverändert vom B511-Kriterium,
  nicht aus einer neuen Bewertung des Eingriffs.
- Bereits im Sham fehlendes Antwortfeuer ist eine interne Negativkontrolle:
  Dort gibt es kein frühes Einzelmotorfeuer, das entfernt werden kann.
  Schlechte Korrektheit allein ist kein Beleg für falsches Maskierungs-
  Timing. Die Hypothese betrifft den Zeitpunkt, nicht die Lernleistung.

## Reproduktion

```sh
cmake -S . -B /pfad/auf/ssd/build -DCMAKE_BUILD_TYPE=Release
cmake --build /pfad/auf/ssd/build --target eve_research_stage_c1 -j 4
/pfad/auf/ssd/build/eve_research_stage_c1 /pfad/auf/ssd/results 64 both 0 10 1 \
  motor-cohort research/results/c2/matched-checkpoints/c1-replay-seeds.txt
python3 scripts/check-c2-motor-cohort.py \
  /pfad/auf/ssd/results/additional-probes/c2-motor-cohort.csv \
  research/results/c2/matched-checkpoints/c1-replay-seeds.txt \
  research/results/c2/matched-motor/seeds.txt
```

## Ergebnis


Alle 38 Seeds und 76 Seed/Empfänger-Paare sind in den Daten enthalten.
In den sechs bekannten Fällen waren 6/12 Paare strukturell geeignet.
In den übrigen 32 Fällen waren 0/64 Paare geeignet.
Die Maske erreichte den vorgesehenen Einzelimpuls in 6 bekannten
und 0 übrigen Paaren. Das genaue Timing-Muster aus 048
trat in 6 bekannten und 0 übrigen Paaren auf.

Außerhalb der bekannten sechs Fälle gab es in dieser Archivkohorte
unter der vorab festgelegten 2/1-Bedingung keine geeignete Kontrolle.
Das ist **keine** unabhängige Bestätigung und **keine** beobachtete
Nullwirkung bei den übrigen Fällen: Das zu prüfende Paar war dort
gar nicht vorhanden. Auch die Negativkontrolle „kein Sham-Feuer
trotz anwendbarer Maske“ wurde nicht erreicht. Ein zukünftiger Test
braucht gezielt vorab definierte Kontrollzustände oder neue Seeds
mit nachgewiesener struktureller Eignung, ohne Auswahl nach Motorwirkung.

Die B511-Korrektheit änderte sich in 0 bekannten und
0 übrigen anwendbaren Paaren. Von den bekannten
Fällen war weder der Sham noch die Maske korrekt.
839/839 Kerntests und 12/12 Strukturprüfungen bestanden.
Rohdaten und maschinelle Zusammenfassung: `research/results/c2/motor-cohort/`.
