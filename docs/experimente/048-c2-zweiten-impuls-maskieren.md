# C.2: Zweiten Impuls nur in der Antwortphase maskieren

047 fand in sechs rückblickend ausgewählten Fällen denselben Ablauf:
Bei Gewicht 1 der ersten Kante bleibt Potential 1 stehen. Erst der
zweite Eingang (+1) erreicht die Schwelle 2. Das einzelne Motorfeuer
in Phase 1 verhindert den Explorationsschritt. Bei Gewicht 0 (und
auch 2, aber mit einer anderen Vorgeschichte) feuert in Phase 1 kein
Motor, in der nachfolgenden Exploration feuern beide.

EVEs Gegenprobe übersetzt die Erklärung in eine widerlegbare Vorhersage:
Bei genau diesen sechs Zuständen darf die ausschließliche Maskierung
des zweiten, tatsächlich wirksamen Eingangs in Phase 1 weder Phase 0
noch den Startzustand ändern. Nach nachgewiesener Maskierung muss das
Phase-1-Feuer ausbleiben, und die anschließende Exploration muss wieder
beide Motoren auslösen. Bleibt einer dieser Schritte aus, ist die
konkrete Erklärung unvollständig; das allein benennt keinen Parallelpfad.

## Arme und Prüfung

- 0–5: unveränderte Kontrollen aus 047.
- 6: gleicher Zustand wie Arm 2 (erste Kante auf 1); zweite Kante
  vor Phase 1 auf ihren unveränderten Wert 1 setzen und danach nochmals
  1 schreiben. Vor und nach jedem Schein-Eingriff muss der
  Fingerabdruck gleich bleiben, die vollständige Spur muss Arm 2
  entsprechen. Erwartet ist **ein** Motorfeuer in Phase 1, wie in Arm 2.
- 7: gleiche Ausgangslage und gleiche Eingriffszeitpunkte; zweite
  Kante nur während Phase 1 auf 0, danach wieder auf 1. Keine Änderungen
  an der laufenden Lerntrajektorie oder an der Laufzeit-Implementierung.
  Die Prüfspur muss genau das erwartete Eingangsereignis mit Gewicht 0
  erfassen. Schwelle, Potential vor dem Impuls und Refraktärstatus
  sollen zwischen 6 und 7 gleich sein.

## Reproduktion

```sh
cmake -S . -B /pfad/auf/ssd/build -DCMAKE_BUILD_TYPE=Release
cmake --build /pfad/auf/ssd/build --target eve_research_stage_c1 -j 4
/pfad/auf/ssd/build/eve_research_stage_c1 /pfad/auf/ssd/results 64 both 0 10 1 \
  matched-motor-mask research/results/c2/matched-motor/seeds.txt
python3 scripts/check-c2-motor-mask.py \
  /pfad/auf/ssd/results/additional-probes research/results/c2/matched-motor
```

Der Prüfskriptvergleich prüft 047s komplette Motor-Traces für die
unveränderten Arme, den einzelnen wirksamen Beitrag in den neuen
Armen, die Motorphasen und die unveränderte Korrektheit.

## Ergebnis

Die Vorhersage hielt in **6/6** gematchten Fällen stand. Das
beobachtete Gewicht am zweiten Impuls war im Sham 1, bei der
Maskierung 0. Vor diesem Impuls stand das Potential in beiden
Armen bei 1; Refraktärsperre war in beiden Armen aus und die
Schwelle war 2. Der Sham erreichte die Schwelle und feuerte in
Phase 1 genau einen Motor (4× A, 2× B). Die Maskierung blieb bei
Potential 1: kein Motorfeuer in Phase 1, danach in der
Exploration beide Motoren (6/6). Die gewertete Korrektheit
änderte sich in keinem Fall.

Die Motor-Traces der sechs ursprünglichen Diagnose-Arme stimmen
mit 047 überein. Alle sechs neuen Sham-Traces stimmen vollständig
mit dem jeweiligen Arm 2 überein. 839/839 Kerntests und 12/12
Strukturprüfungen bestanden.

Damit war der beobachtete zweite Eingang in diesen sechs Zuständen
unter Gewicht 1 **notwendig** für das frühe einzelne Motorfeuer.
Er war nicht für die allgemeine Richtigkeit der Handlung nachweislich
nötig. Das Resultat verallgemeinert nicht auf unselektierte Zustände
und schließt andere Pfade in anderen Zuständen nicht aus.
Rohdaten und Auswertung: `research/results/c2/matched-motor-mask/`.
