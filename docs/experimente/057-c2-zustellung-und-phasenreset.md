# C.2: Welche Aktivität vor der neuen Spur fehlte

056 zeigte für vier neue Spuren dieselbe Lage: Die untersuchte
Kante stand noch im lokalen Ereignisspeicher, erfüllte aber
`active_phase` nicht. 057 verbindet die Bildungsentscheidung mit
drei getrennt beobachteten Ereignistypen: Feuer des zugehörigen
Senders mit der Kante im Ausgang, tatsächlicher Eingangsimpuls
auf dieser Kante und Reset der Eingangsphase des Empfängers.

Zum Review: Die Zuordnung zu `reset_neuron` trifft auf diesem
Quellstand nicht zu. Der konkrete Pfad ist
`Network::reset_incoming_activity`. Runtime ruft ihn nach einem
Empfängerfeuer mit `active_phase` auf. Ein zweiter Pfad liegt im
Stammhirn beim Erreichen des Aktivitätsphasenlimits; die Sonderregel
vermeidet den dortigen Reset, wenn Runtime ihn nach der Spurbildung
übernimmt. Einzelne Zähler werden zudem im alten Impulslernzweig
zurückgesetzt, der hier per `learning_enabled=false` deaktiviert
ist. In den vier Fällen war kein Restore nötig oder beteiligt.

## Befund

**In allen vier Fällen wurde die Kante tatsächlich zuletzt bei
Gewicht 0 beliefert. Danach feuerte der Empfänger und setzte die
Eingangsphase zurück; erst danach kam die Stärkung 0→1. Bis zur
neuen Spurbildung kam kein weiterer Impuls über diese Kante an.**
Sie blieb im Ereignisspeicher, aber ihre alte Aktivität war für
die neue Phase nicht mehr gültig. Es gibt in diesen vier Fenstern
keinen Beleg für eine nach der Stärkung gesendete, aber verlorene
Übertragung.

| Seed | Kante | Senderfeuer | Eingang auf Kante | Reset nach Empfängerfeuer | Stärkung | Neue Spurbildung |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 2720320 | 51 | 447 | 448 | 490 | 503 | 528 |
| 2740320 | 48 | 139 | 140 | 175 | 189 | 212 |
| 2745323 | 48 | 138 | 139 | 175 | 187 | 212 |
| 2745323 | 49 | 362 | 363 | 400 | 416 | 439 |

Die Zahlen sind Ereignisnummern im jeweiligen Lauf. Es sind vier
ausgewählte Fenster in drei Seeds, **kein allgemeiner Beleg** gegen
die Lernregel oder für längere bzw. künstlich konservierte Spuren.
Die Beobachtung trennt die fehlende erneute Aktivierung vom
Gewichtsbudget, von Spurablauf und von Kandidatenverdrängung.
Ob gezielte erneute Exposition nach einer ersten Stärkung mehr
robustes Lernen erzeugt, wäre eine neue Versuchsfrage.

## Reproduktion

Dieselben 16 Seeds, Episoden, Lernparameter und Handlungen wie
050–056. Vergleichsdaten blieben bytegleich; die beiden neuen
Läufe unterscheiden sich nur bei Laufzeitmesswerten. Kein
Verhalten geändert. Die Beobachtung unterscheidet den Reset nach
Empfängerfeuer vom Reset am Phasenlimit.

```sh
cmake -S . -B /pfad/auf/ssd/build -DCMAKE_BUILD_TYPE=Release
cmake --build /pfad/auf/ssd/build --target eve_research_stage_c1 -j 4
b=/pfad/auf/ssd/results
/pfad/auf/ssd/build/eve_research_stage_c1 "$b" 4 confirmation 2 5 0 \
  fresh-phase-audit research/results/c2/fresh-cohort/seeds.txt
python3 scripts/check-c2-fresh-phase-audit.py "$b/additional-probes/c2-fresh-phase-events.csv"
```

Rohdaten: `research/results/c2/fresh-phase-audit/`.

