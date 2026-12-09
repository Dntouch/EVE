# C.2: Feuerzeitpunkte vor dem Feedback

**Hypothese:** Die Ablation kann den ursprünglichen Feuerzeitpunkt
beseitigen, ohne die Empfängeraktivität über die ganze Episode zu beseitigen.
Umgekehrt schließen gleiche Empfängerzeitpunkte Unterschiede am Motor nicht
aus. Beobachtung eines Zeitpunkts identifiziert noch keinen Pfad.

**Versuch:** Die 223 aus dem C.2-Seed-Audit bekannten Kandidaten aus jeweils
identischen Ausgangszuständen erneut ausführen. W0 ist der natürliche Lauf,
W1 setzt das Kandidatengewicht vor der Handlung auf null, W2 ist die
Identitätskontrolle. Die Zeitreihe enthält vor dem Feedback alle Feuerzeiten
des ausgewählten Empfängers und beider Motoren. Sie beeinflusst weder
Kandidatenauswahl noch Laufzeitlogik. Vergleich auf simulierter Zeit statt
auf der bei Ablation ggf. verschobenen Ereignisnummer.

## Ergebnis

| Empfänger unter W1 | Handlung gleich | Handlung anders |
| --- | ---: | ---: |
| Identische Feuerzeitreihe | 72 | 23 |
| Zum gewählten Zeitpunkt weiterhin aktiv, andere Feuerzeiten ändern sich | 1 | 2 |
| Gewählter Zeitpunkt fehlt, späteres Feuer vorhanden | 0 | 42 |
| Gar kein Feuer vor Feedback | 2 | 81 |

- 42/223: Der Empfänger bleibt auf Episodenebene aktiv, obwohl der
  beobachtete Feuerzeitpunkt fehlt. In allen 42 Fällen ändert sich die Handlung.
- 23/223: Die Handlung ändert sich trotz identischer Empfänger-Feuerzeitreihe.
  Das lokalisiert den verantwortlichen Pfad noch nicht.
- 2/223: Der Empfänger fällt vor Feedback ganz aus, aber beide
  Motorzeitreihen bleiben gleich. Das ist der beste Einstieg für eine
  gezielte Untersuchung von alternativen Pfaden.
- In diesen ausgewählten W0-Episoden ist kein Impuls der Kandidatensynapse
  mit *kleinerem* Zeitstempel als die ausgewählte Entscheidung beobachtet
  worden. Das entkräftet eine konkrete Sorge in dieser Stichprobe, macht W1
  aber nicht zu einer Batch-Ablation: Einflüsse im selben Batch und auf
  spätere Impulse bleiben unbegrenzt.
- W0/W2 sind für alle 223 Kandidaten zeitlich identisch. 839 Kerntests und
  12 Strukturprüfungen bestanden. Standard-C.2 und bereits archivierte
  Audit-Endpunkte blieben bytegleich (Laufzeiten ausgenommen), wie auch die
  neuen Zeitreihen in zwei unabhängigen Läufen.

## Reproduktion

```bash
set -e
ulimit -c 0
work=$(mktemp -d "$HOME/.cache/eve-c2-timing.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export TMPDIR="$work"
make -j2 BUILD_DIR="$work/build" "$work/build/eve_research_stage_c2" \
    "$work/build/eve_tests" "$work/build/eve_structural_safety_preflight"
"$work/build/eve_structural_safety_preflight" "$work/preflight.csv"
"$work/build/eve_tests"
for run in a b; do
    "$work/build/eve_research_stage_c2" "$work/$run" 64 both audit
done
cmp "$work/a/action-timing.csv" "$work/b/action-timing.csv"
cmp "$work/a/action-timing.csv" research/results/c2-action-timing/action-timing.csv
python3 scripts/summarize-c2-action-timing.py "$work/a/action-timing.csv" \
    "$work/a/predictive-comparison.csv" |
    cmp - research/results/c2-action-timing/summary.csv
```

**Frage für EVE-Agent:** In den Fällen 900008 und 901008 mit
unveränderter Motorzeitreihe trotz ausgefallenem Empfänger: Welche
Eingangsbatches halten das ursprüngliche Motorfeuer aufrecht? Als
Gegenprobe zuerst W1 gegen eine auf den gewählten Kandidatenimpuls
begrenzte, zustandsneutrale Intervention vergleichen. Keine neue Lernregel.
