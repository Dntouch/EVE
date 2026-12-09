# C.2: Warum die neue Lernspur die alte Kante nicht enthielt

EVEs Gegenprüfung zu 055 hat recht: Eine Spur direkt vor dem
Modulationskontakt ist kein Nachweis darüber, wie sie gebildet wurde.
Die von EVE vorgeschlagene dritte Erklärung war eine direkte Neubildung
durch das positive Schreibereignis. Im Code trennt
`Runtime::process_impulse` Modulation von normalen Impulsen: der
Modulationspfad schreibt und kehrt zurück, ohne eine Spur zu erzeugen.
Der Replay prüft zusätzlich Ursprung und Ereignisreihenfolge konkret.

Im Modus `fresh-trace-formation-audit` wird bei G3-Spurbildung
(Einzelimpuls und Batch) vor dem Zurücksetzen der Eingangsaktivität
protokolliert: auslösende Eingangsimpulse, lokaler Ereignisspeicher,
aktive Einträge darin und tatsächlich ausgewählte Kanten. Die
modusspezifische Einzelkontaktspur anderer Plastizitätsregeln ist
nicht Gegenstand dieser Messung. Unveränderte 16 Seeds, Episoden
und Parameter; Exporte aus 050/053/054/055 blieben bytegleich.
Die zwei Diagnoseläufe stimmen bis auf Laufzeitmesswerte überein.

## Befund

**In allen vier späteren Fenstern stand die untersuchte Kante noch im
lokalen Ereignisspeicher (G3), hatte zum Bildungszeitpunkt aber
Aktivitätszähler 0.** `active_phase` schließt solche Einträge aus.
Jeweils zwei andere Kanten wurden ausgewählt, bei Platz für acht.
Die alte Kante war nicht unter den auslösenden Eingängen. Die neue
Spur entstand an einem regulären lokalen Eingangsereignis, vor dem
ersten Modulationskontakt des Fensters. In diesen vier Fällen
entstand sie also nicht durch das Modulationsschreiben; auch ein
voller Kandidatenspeicher verdrängte die Kante nicht.

| Seed | Kante | Bildung (Ereignis) | Erster späterer Modulationskontakt (Ereignis) | Auslöser | Ausgewählt |
| --- | ---: | ---: | ---: | ---: | --- |
| 2720320 | 51 | 528 | 550 | 3 | 1, 3 |
| 2740320 | 48 | 212 | 230 | 30 | 0, 30 |
| 2745323 | 48 | 212 | 229 | 31 | 1, 31 |
| 2745323 | 49 | 439 | 462 | 2 | 0, 2 |

Das erklärt, warum die vier neuen Spuren die Kante nicht enthielten,
aber nicht, *warum* sie in der relevanten Phase inaktiv war. Dazu müsste
man Senderfeuer, tatsächliche Zustellung und den letzten Reset der
Zielphase zeitlich trennen. Keine Änderung der Lernregel getestet.

## Reproduktion

```sh
cmake -S . -B /pfad/auf/ssd/build -DCMAKE_BUILD_TYPE=Release
cmake --build /pfad/auf/ssd/build --target eve_research_stage_c1 -j 4
b=/pfad/auf/ssd/results
/pfad/auf/ssd/build/eve_research_stage_c1 "$b" 4 confirmation 2 5 0 \
  fresh-trace-formation-audit research/results/c2/fresh-cohort/seeds.txt
python3 scripts/check-c2-fresh-trace-formation-audit.py \
  "$b/additional-probes/c2-fresh-trace-formations.csv"
```

Rohdaten: `research/results/c2/fresh-trace-formation-audit/`.

