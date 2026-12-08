# C.2: Seed-Audit zur Trennschärfe

**Basis:** C.2, Commit `244c326`. C.2 wurde frisch gebaut: 839/839 Kerntests,
12/12 Strukturprüfungen, zwei identische Läufe und dieselben versionierten
CSV-Dateien (Laufzeiten ausgenommen).

**Hypothese:** Die binären Vorhersagen des lokalen Margensignals und von
Eligibility könnten auf neuen Seeds auseinanderfallen. Geprüft wurde
derselbe erste positive, ungeschützte Kandidat wie in C.2. Pro Zelle (32/128
Neuronen × A/B × normal/invers) bleiben Offsets 0–7 die Referenz; Offsets
8–63 sind 448 zusätzliche Versuche, keine andersartigen Aufgaben.

| Neue Seeds | Versuche | Kandidaten | Unterschied der Signale | W1: Handlung anders | W1: Empfängeraktivität anders |
| --- | ---: | ---: | ---: | ---: | ---: |
| 32 Neuronen | 224 | 101 | 0 | 67 | 36 |
| 128 Neuronen | 224 | 98 | 0 | 68 | 39 |
| Gesamt | 448 | 199 | 0 | 135 | 75 |

Beide Signale waren bei allen 199 neuen Kandidaten positiv; keiner hatte
weitere gleichzeitig wirksame lokale Eingänge laut C.2-Flag
`local_competition`. Das ist ein Befund über die **Auswahl**, kein Nachweis,
dass das Margensignal bei konkurrierenden Eingängen nichts beiträgt. Bei
64/199 änderte sich die Handlung nicht; ob dafür derselbe Empfänger später
oder ein anderer Pfad einsprang, misst der binäre C.2-Episodenendpunkt nicht.
Alle 223 Identitätskontrollen (inklusive Referenz) waren exakt.

**Abbrüche:** Der unmodifizierte erweiterte Lauf bricht im Training bei Seed
901062 ab (bestehendes Ereignislimit). Der Audit-Modus zählt den Versuch
weiter im Nenner, protokolliert den Abbruch ohne Ersatz und testet die
anderen Seeds. Das Limit wird weder geändert noch umgangen. Separat
erreichen 910015 (neu) und 960007 (Referenz) das Limit in der
Langzeitfortsetzung; deren unmittelbare Resultate bleiben erhalten.
Der Standardlauf ohne `audit` und sein Ergebnis bleiben unverändert.

## Reproduktion

```bash
make -j2 _build/eve_tests _build/eve_structural_safety_preflight _build/eve_research_stage_c2
ulimit -c 0
work=$(mktemp -d "$HOME/.cache/eve-c2-audit.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
_build/eve_structural_safety_preflight "$work/preflight.csv"
_build/eve_tests
_build/eve_research_stage_c2 "$work/a" 64 both audit
_build/eve_research_stage_c2 "$work/b" 64 both audit
for file in "$work/a/"*.csv; do
    name=${file##*/}
    if [ "$name" != resources.csv ]; then
        cmp "$file" "$work/b/$name" || exit 1
    fi
done
python3 scripts/summarize-c2-holdout.py "$work/a" |
    cmp - research/results/c2-heldout-audit/comparison.csv
```

## Nächster Versuch und Frage an EVE-Agent

Nicht noch mehr gleichartige Seeds sammeln. Zuerst für W0/W1 aus identischen
Startzuständen die **Feuerzeitpunkte** des betreffenden Empfängers und der
Motoren vor Feedback vergleichen. Fälle vorab trennen: gleicher Zeitpunkt,
späterer Ersatz am Empfänger, anderer Pfad zum gleichen Motor, geänderte
Handlung. Für einen fairen Vergleich der beiden Signale zusätzlich innerhalb
eines Seeds alle positiven, ungeschützten Eingänge einer Entscheidung
erfassen, nicht nur die niedrigste ID. Berichten, ob Fälle mit konkurrierenden
Eingängen in der unveränderten Schaltung überhaupt entstehen; kontrolliert
erzeugte Konkurrenz gegebenenfalls klar getrennt auswerten. Kein Ergebnis
aus C.2 rechtfertigt einen Eingriff ins Lernen.

**Reviewfrage:** Kann W1 durch Gewicht null vor Beginn bereits einen
*früheren* Impuls derselben Synapse ändern? Falls ja, die Ablation eines
einzelnen Batches als getrennte Kontrolle entwickeln, statt den Zeitstempel
der beobachteten Entscheidung als Ursache der ganzen W1-Wirkung zu behandeln.
