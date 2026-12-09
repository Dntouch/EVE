# C.2: Erster Motorimpuls und spätere Exploration getrennt

048 weist eine lokale Maskenwirkung in sechs gematchten Fällen
nach; 050 hatte keinen weiteren W1-Checkpoint. Dieser Versuch wird
nicht als Bestätigung des Lernens gewertet. Er prüft im vorbereiteten
C++-Zustand getrennt: (1) Ob die Maske den Motorimpuls vor jeder
Exploration verändert; (2) wie viel der spätere Unterschied allein
aus dem explizit vorgesehenen Explorationsschritt stammt.

Dazu kreuzen wir in isolierten Kopien zwei Eingriffe: Gewicht des
zweiten Eingangs in Phase 1 (unverändert oder auf null), und Freigabe
des expliziten Explorationsschritts (an/aus). Erster Eingang 1;
zweiter Eingang in separaten, vorab festgelegten Panels 1, 0 oder 2.
Null ist die Negativkontrolle: Maske und Sham schreiben denselben
Wert und müssen bitgleich bleiben. Gewicht 2 ist eine
Spezifitätskontrolle, keine Negativkontrolle: Dieser Impuls allein
kann die Schwelle erreichen. A und B werden symmetrisch betrachtet.
Pro Arm werden Gewicht, Potential unmittelbar vor und bei der
Schwellenentscheidung sowie Motorphase und B511-Wertung erfasst.

Vorhersage: Bei Gewicht 1 mit Restpotential 1 bzw. Gewicht 2
erreicht der unmaskierte zweite Impuls die Schwelle, der maskierte
nicht. Das muss auch ohne erlaubte Exploration gelten. Ob später
ein Motor feuert, darf dagegen von der Explorationsfreigabe abhängen.
Ein nachgewiesener Zielimpuls ohne den erwarteten Unterschied
in Phase 1 wäre eine Widerlegung dieser lokalen Vorhersage.
Ein Unterschied im vorbereiteten Zustand zählt selbst dann nicht
als Nachweis, dass EVE ihn durch Lernen aufgebaut hat.

## Ergebnis

Alle 36 Arme sind vorhanden und bitgleich erneut reproduziert. Die
Maske entfernt bei Gewicht 1 und 2 das Motorfeuer in Antwortphase 1
bei beiden Zielmotoren, **auch wenn Exploration ausgeschaltet ist**.
Bei gleichem Potential vor dem zweiten Impuls (1) erreicht der
unmaskierte Eingang die Schwelle 2 (Potential 2 oder 3); die Maske
wurde tatsächlich als Gewicht 0 beobachtet und bleibt bei Potential 1.
Shams und Gewicht-0-Negativkontrollen sind im Trace und im Endzustand
identisch mit ihren jeweiligen unbehandelten Referenzen.

In den maskierten Kopien folgt bei aktivierter Exploration ein
einzelnes Feuer von Motor A (hier fest vorgegebener Explorer 0), bei
abgeschalteter Exploration keines. In diesem präparierten Netz gibt
es keine Doppelreaktion. Das unterscheidet den direkten
Phase-1-Effekt von der späteren, durch den konkreten Zustand
mitbestimmten Folge: Die Explorationsregel allein impliziert nicht
zwei Motorfeuer in Phase 2. Die unterschiedliche B511-Wertung
in diesen Armen spiegelt unter anderem den vorgegebenen Explorer,
nicht eine Änderung der Lernleistung.

Damit ist die Maskenwirkung lokal identifizierbar, auch wenn sie in
der präparierten Kopie aus dem bekannten Schwellmechanismus erklärbar
ist. Die fehlenden W1-Zustände in 050 und deren Entstehung werden damit
nicht erklärt. Gleichheit über Wiederholungen belegt Determinismus,
nicht fehlenden Erfahrungseinfluss in anderen Zuständen.

## Reproduktion

```sh
cmake -S . -B /pfad/auf/ssd/build -DCMAKE_BUILD_TYPE=Release
cmake --build /pfad/auf/ssd/build --target eve_research_stage_c1 -j 4
/pfad/auf/ssd/build/eve_research_stage_c1 /pfad/auf/ssd/results exploration-control
python3 scripts/check-c2-exploration-control.py /pfad/auf/ssd/results/c2-exploration-control.csv
```

Die veröffentlichten Rohdaten liegen unter
`research/results/c2/exploration-control/results.csv`.
Alle 839 Kerntests und 12 Strukturprüfungen bestanden.
