# C.2: Motorpfad nach 128 weiteren Erfahrungen

## Fragestellung

046 zeigte bei sechs W1-Zustandskopien: Die Abwertung 2→1 beseitigt die
Doppelreaktion der Episode, 2→0 dagegen nicht. Der Befund betrifft andere
Eingänge zum ursprünglichen Empfänger, nicht die ursprünglichen Kanten.
EVEs Gegenprobe: Der Eingriff muss den wirksamen Eingang **vor** der
Motorentscheidung ändern. Ein nicht erreichter oder zu spät erreichter Pfad
ist kein aussagekräftiger Nullbefund.

Die sechs Seed/Kanten-Paare sind aus den archivierten 046-Zeilen festgelegt,
nicht anhand der neuen Traces. Für jede Variante wird der gleiche Zustand
kopiert; Wachstum und autonome Exploration sind deaktiviert. Der explizite
Explorationsschritt des B511-Paradigmas bleibt erhalten und ist von der
Antwortphase getrennt. Es wird kein Feedback für die Diagnose-Episode
geschrieben. Motorentscheidung bedeutet hier die beobachteten A/B-Feuer
getrennt nach Phase 0 (erster Reiz), Phase 1 (zweiter Reiz) und Phase 2
(Explorationsschritt, nur wenn in Phase 1 kein Motor feuert). Die
Ereignisnummern geben die Reihenfolge innerhalb eines Arms an, nicht eine
identische Ereignisposition über verschiedene Arme hinweg.

Die Arme 0–5 sind wie in 046: unverändert, Sham mit Gewicht 2,
Gewicht 1, Gewicht 0, isoliert funktionale Alternativen auf 0,
sowie Gewicht 1 und isoliert funktionale Alternativen auf 0.
Der Sham muss sowohl beim Zustandsfingerabdruck als auch im
Ereignisverlauf mit der Referenz übereinstimmen.

## Reproduktion

```sh
cmake -S . -B /pfad/auf/ssd/build -DCMAKE_BUILD_TYPE=Release
cmake --build /pfad/auf/ssd/build --target eve_research_stage_c1 -j 4
/pfad/auf/ssd/build/eve_research_stage_c1 /pfad/auf/ssd/results 64 both 0 10 1 \
  matched-motor research/results/c2/matched-motor/seeds.txt
python3 scripts/check-c2-matched-motor.py \
  /pfad/auf/ssd/results/additional-probes/c2-matched-motor.csv \
  research/results/c2/matched-checkpoints/c2-matched-checkpoints.csv.gz
```

Der optionale Beobachter protokolliert nur im Diagnosemodus; er ändert
weder das Netz noch die Entscheidungsschwelle. Die Beobachtung enthält
die angewandten Gewichte, das Potential vor und zum Entscheidungszeitpunkt,
Art und Phase des Ereignisses und den Zustand der Refraktärsperre.

## Ergebnis

Alle sechs Fälle reproduzieren das gleiche Ablaufmuster. Der erste Eingang
erreicht mit Gewicht 2 sofort die Schwelle; mit 1 bleibt ein Potential von 1
stehen, mit 0 bleibt der Empfänger bei 0. Der zweite Eingang liefert in allen
drei Armen denselben Beitrag (+1). Nur im Gewicht-1-Arm erreicht er noch in
Phase 1 die Schwelle 2 (statt 1). Die Ereignisreihenfolge ist zweiter
Eingang → Empfänger → direkter Motoreingang → einzelnes Motorfeuer
(viermal A, zweimal B). Das Einzelmotorfeuer verhindert den anschließenden
Explorationsschritt. Bei Gewicht 2 oder 0 feuert in Phase 1 kein Motor;
in der Exploration feuern beide. Gewicht 2 und 0 sind deshalb nur in der
zusammengefassten Aktion gleich, nicht im Zeitverlauf: Gewicht 2 hat
zusätzlich ein frühes Motorfeuer nach dem ersten Reiz, Gewicht 0 nicht.

Damit lässt sich die nichtmonotone **Handlungsänderung** für diese sechs
Fälle erklären, ohne einen kompensatorischen Parallelpfad anzunehmen.
Die Phase-1-Entscheidung änderte sich vor Feedback, die gewertete
Korrektheit nicht. Das ist keine neue Lernregel, keine Aussage über
Häufigkeiten in unselektierten Fällen und kein Beweis gegen Parallelpfade
anderswo. Konkrete Gegenprobe: Nur den beobachteten zweiten Impuls in
Phase 1 maskieren (mit unverändertem Sham) und prüfen, ob der Unterschied
im Explorationsschritt verschwindet. Die isolierte Alternativgruppe
aus 046 ersetzt diese phasenspezifische Gegenprobe nicht.

Prüfungen: 6/6 zeitlich passende vollständige Traces und identische Sham-Traces;
alle Checkpoint-Zeilen dieser sechs Replays stimmen mit 046 überein;
839/839 Kerntests, 12/12 Strukturprüfungen. Rohdaten und maschinelle
Zusammenfassung liegen unter `research/results/c2/matched-motor/`.
