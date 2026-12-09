# C.2: Was fehlt für den Schritt von Gewicht 1 auf 2?

## Fragestellung

Nach Versuch 053 waren drei Fälle zu unterscheiden: kein weiterer
positiver Impuls am Empfänger, Impuls ohne Auswertung der betrachteten
Kante oder Auswertung mit blockiertem Schreibvorgang. Der Replay
verwendet exakt dieselben 16 Seeds und dieselben ersten 16 Episoden wie
050/053. Es wird keine Lernregel oder Konfiguration verändert.

Die Messung erfasst im Modus `fresh-modulation-audit` positive
Modulationsimpulse direkt vor der lokalen Verarbeitung, wenn am
Empfänger eine neu gewachsene Kante mit Gewicht 1 liegt. Der getrennte
Kandidatenexport erfasst alle Auswertungen neuer Kanten unter positiver
Modulation, auch ohne Gewichtsänderung und unabhängig vom Startgewicht.
So werden nie ausgewertete Kanten nicht mit unveränderten
Schreibversuchen verwechselt. Die bisherigen beiden Exporte über
Kantenentwicklung und geänderte Schreibvorgänge sind bytegleich mit
050/053. Die neuen Exporte wurden in einem zweiten Lauf bytegleich
reproduziert.

## Ergebnis

- Pro Seed: 32 Neuronen und **40 Ausgangskanten**. Über die 16
  getrennten Netze wuchsen insgesamt 215 neue Kanten; acht erreichten
  mindestens einmal Gewicht 1. Die Schwelle ist 2, das
  Plastizitätslimit ist 3.
- Alle acht Empfänger sahen im Zustand Gewicht 1 erneut positive
  Modulation. Es gab **72 belegte Impulse** mit genau einer solchen
  Kante, davon 52 zur selben simulierten Zeit wie ihre jeweils letzte
  Stärkung (aber mit späterer Ereignisnummer) und 20 in späteren
  Episoden.
- In **keinem** dieser 72 Fälle wurde die betreffende Kante als
  Kandidat ausgewertet. Alle 13 aufgezeichneten positiven
  Kandidatenauswertungen der neuen Kanten begannen bei Gewicht 0 und
  schrieben 1. Kein beobachteter Schritt von 1 auf 2 wurde vom
  Gewichtslimit oder Eingangsbudget abgelehnt: Die Auswertung kam
  gar nicht bis zu diesen Prüfungen.

Das grenzt die Ursache in diesem Versuchsfenster ein. Es zeigt noch
nicht, warum die betreffende Lernspur jeweils fehlte, übersprungen
wurde oder die Kante nicht enthielt. Als Folgemessung bieten sich die 20
Impulsereignisse in späteren Episoden an: Feedback-Ursprung,
Ablauf/Verbrauch der Spur und Aufnahme der Kante in die Kandidatenliste
anhand bestehender Ereignisse getrennt prüfen. Noch nichts am
Lernverhalten ändern.

## Reproduktion

```sh
cmake -S . -B /pfad/auf/ssd/build -DCMAKE_BUILD_TYPE=Release
cmake --build /pfad/auf/ssd/build --target eve_research_stage_c1 -j 4
a=research/results/c2/fresh-cohort
b=/pfad/auf/ssd/results
/pfad/auf/ssd/build/eve_research_stage_c1 "$b" 4 confirmation 2 5 0 \
  fresh-modulation-audit "$a/seeds.txt"
cmp "$a/prospective-connections.csv" "$b/prospective-connections.csv"
cmp research/results/c2/fresh-weight-events/writes.csv "$b/eligibility-modulation-analysis.csv"
python3 scripts/check-c2-fresh-modulation-audit.py "$b/additional-probes"
```

Die drei Rohdatentabellen stehen unter
`research/results/c2/fresh-modulation-audit/`.

