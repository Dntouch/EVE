# C.2: Verbrauch oder Ablauf der Lernspur?

054 zeigte 72 positive Modulationsimpulse, während eine neue Kante
beim Empfänger Gewicht 1 hatte, aber keine Auswertung dieser Kante.
Die 20 Impulse in späteren Episoden verteilen sich auf **vier**
Fenster in **drei** Seeds, jeweils fünf Kontakte zur selben simulierten
Zeit. Jedes Fenster beginnt genau 16 Ticks nach der letzten Stärkung,
also zur geplanten Ablaufzeit der damaligen Spur. Das ist zunächst
eine Korrelation, kein Nachweis ihres Ablaufs.

Die Messung verwendet dieselben 16 Seeds, Episoden, Lernparameter
und Ergebnisse wie 054. Sie protokolliert die vorhandenen
Spurgenerationen vor der Verarbeitung der 72 Impulse sowie erfolgreiche
Spurentfernungen durch Ablauf oder Verbrauch. Die Kanten-, Schreib-
und Modulationsdaten aus 050/053/054 bleiben bytegleich. Zwei
Diagnoseläufe liefern dieselben Messdaten; Laufzeitmesswerte sind ausgenommen.

## Befund

In allen vier späteren Fenstern wurde die ursprüngliche Spur
**bereits beim 0→1-Schreibereignis verbraucht**, nicht erst nach 16 Ticks.
Beim ersten der fünf späteren Kontakte lag jeweils eine neue, nicht
aus Feedback stammende und noch nicht abgelaufene Spur vor. Sie
enthielt die untersuchte Kante nicht. Der erste Kontakt verbrauchte
diese neue Spur; die vier weiteren Kontakte im selben Fenster fanden
keine Spur vor. Auch bei den 52 positiven Impulsen unmittelbar nach
einer Stärkung sah der Empfänger keine Spur.

| Seed | Episode (ab 0) | Kante | Empfänger | Stärkung / alte Generation | Erster späterer Empfang / neue Generation (Tick) |
| --- | ---: | ---: | ---: | --- | --- |
| 2720320 | 12 | 51 | 5 | 180 / 8 | 196 / 9 |
| 2740320 | 5 | 48 | 4 | 68 / 3 | 84 / 4 |
| 2745323 | 5 | 48 | 5 | 68 / 3 | 84 / 4 |
| 2745323 | 10 | 49 | 4 | 148 / 7 | 164 / 8 |

Damit erklärt der bloße 16-Tick-Ablauf **diese Fälle nicht**.
Eine dauerhaftere Spur oder eine andere Lernregel ist damit weder
begründet noch getestet. Nächste prüfbare Frage: War die Kante beim
Bildungsereignis der neuen Generation überhaupt aktiv bzw. als
lokaler Kandidat verfügbar, oder war sie verfügbar und wurde bei der
Auswahl verdrängt? Das lässt sich an diesen vier Generationen prüfen,
ohne Verhalten oder Parameter zu ändern.

## Reproduktion

```sh
cmake -S . -B /pfad/auf/ssd/build -DCMAKE_BUILD_TYPE=Release
cmake --build /pfad/auf/ssd/build --target eve_research_stage_c1 -j 4
b=/pfad/auf/ssd/results
/pfad/auf/ssd/build/eve_research_stage_c1 "$b" 4 confirmation 2 5 0 \
  fresh-trace-audit research/results/c2/fresh-cohort/seeds.txt
python3 scripts/check-c2-fresh-trace-audit.py "$b/additional-probes"
```

Rohdaten: `research/results/c2/fresh-trace-audit/`.

