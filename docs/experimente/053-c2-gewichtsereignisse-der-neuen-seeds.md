# C.2: Ereignisprotokoll der 16 neuen Seeds

In 052 konnte eine nur innerhalb einer Episode erreichte Schwelle
nicht ausgeschlossen werden. Hier werden genau die Seeds und
die ersten 16 Episoden aus 050 erneut ausgeführt und die bereits
vom C.1-Lauf beobachteten tatsächlichen Gewichtsänderungen neuer
Kanten in ihrer Ausgabereihenfolge rekonstruiert.

Für diese konkrete Konfiguration starten strukturell gewachsene
Kanten bei 0 (`Brainstem::attempt_growth`). Impulsgetriebene
Stärkungen einschließlich ihrer Gewichtskonkurrenz sind per
`learning_enabled=false` deaktiviert (`b46_config` über
`b47_config`, `b511_config`, `c1_runtime`).
Während der 16 Episoden werden keine Einrichtungsfunktionen oder
Experiment-Gewichtssetter verwendet. Die hier wirksamen
Modulationsschreibvorgänge kommen über `PlasticityObservation`;
C.1 exportiert alle geänderten Beobachtungen zu gewachsenen
Kanten, nicht bloß beobachtete Kandidaten eines einzelnen Seeds.
Andere Konfigurationen können zusätzliche Schreibpfade haben.

**Ergebnis:** 215 Kanten wurden Zeile für Zeile gegen das Archiv
aus 050 abgeglichen. Der Replay registrierte 22 tatsächliche
Gewichtsänderungen: 13 von 0 auf 1, neun von 1 auf 0, über acht
Kanten. Die rekonstruierten Endgewichte stimmen bei allen 215.
In dieser Reproduktion erreichte keine Kante jemals Gewicht 2,
auch nicht transient zwischen Episodenenden. Das ist auf diese
Seeds, 16 Episoden und diese Konfiguration begrenzt. Es erklärt
weder die Ursache der fehlenden Schwellenüberschreitung noch
die generelle Lernfähigkeit.

## Reproduktion

```sh
cmake -S . -B /pfad/auf/ssd/build -DCMAKE_BUILD_TYPE=Release
cmake --build /pfad/auf/ssd/build --target eve_research_stage_c1 -j 4
a=research/results/c2/fresh-cohort
/pfad/auf/ssd/build/eve_research_stage_c1 /pfad/auf/ssd/results 4 confirmation 2 5 0 \
  fresh-motor-screen "$a/seeds.txt"
python3 scripts/check-c2-fresh-weight-events.py "$a/prospective-connections.csv" \
  /pfad/auf/ssd/results/prospective-connections.csv \
  /pfad/auf/ssd/results/eligibility-modulation-analysis.csv
```

Der ausgeführte Ereignisexport ist in
`research/results/c2/fresh-weight-events/writes.csv` enthalten.
