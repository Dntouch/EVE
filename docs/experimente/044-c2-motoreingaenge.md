# C.2: Welche Impulse erreichen die Motoren?

**Hypothese:** Bei 900008 und 901008 könnte Motor B auch ohne den
ursprünglich ausgewählten Empfänger über einen zweiten Eingang feuern.
Gleiche Motor-Zeitreihen allein konnten das nicht unterscheiden.

**Versuch:** Das erweiterte C.2-Audit beobachtet vor dem Feedback sämtliche
eingehenden Impulse des ausgewählten Empfängers und beider Motoren in drei
festen Seeds. Pro Impuls speichert es Sender, Empfänger, Synapsen-ID,
wirksames Gewicht, Position und Größe des lokalen Batches sowie die
Membranentscheidung. W0 ist der natürliche Lauf, W1 setzt das
Kandidatengewicht vor der Handlungsphase auf null, W2 ist die unveränderte
Identitätskontrolle. Das Ereignislimit und die Laufzeitlogik bleiben gleich.

## Ergebnisse bei t=516

| Seed | Motor-B-Batch W0/W2 | Motor-B-Batch W1 | Motor A W0/W1/W2 |
| --- | --- | --- | --- |
| 900008 | #7 (+0), #8 (+2): feuert | #8 allein (+2): feuert | stumm / stumm / stumm |
| 901008 | #7 (+0), #8 (+2): feuert | #8 allein (+2): feuert | stumm / stumm / stumm |
| 901014 (Positivkontrolle) | #8 (+2): feuert | #7 (0): stumm | stumm / feuert / stumm |

- In 900008 und 901008 fällt Neuron 4 in W1 aus. Dabei verschwinden sein
  motorischer Ausgang #6 (zu A) und #7 (zu B) aus den beobachteten Batches.
  Der schon in W0 aktive Eingang #8 von Neuron 5 zu Motor B bleibt aktiv.
  Er ist der einzige Eingang des entscheidenden W1-Batches und bringt die
  Membran von 0 auf die Schwelle 2. Zu A bleibt nur Hemmung über #9.
- In der Positivkontrolle fällt stattdessen Neuron 5 aus. B verliert #8
  und bleibt stumm. A erhält über #6 allein +2 und feuert zur gleichen
  simulierten Zeit. Die Motoridentität, nicht die Zeit, zeigt den Unterschied.
- Alle 48 Impulszeilen sind bei unabhängiger Wiederholung byteidentisch;
  W0/W2 sind für alle drei Fälle auch inklusive Ereignisnummer identisch.
  Standard-C.2 und bereits archivierte Audit-Endpunkte blieben bytegleich
  (Laufzeiten ausgenommen). 839 Kerntests, 12 Strukturprüfungen und der
  Abgleich der Batches mit den archivierten Feuerzeitreihen bestanden.

Das identifiziert den tatsächlich wirksamen **direkten Eingang** im
beobachteten W1-Batch. Es beweist weder einen neuen, durch die Ablation
gebildeten Pfad noch die unabhängige Notwendigkeit eines einzelnen Impulses
über die ganze Episode. Die beobachtete Alternative existierte bereits in
W0. Der vorhandene Beobachter greift erst nach Auswertung des Batches ab;
für diese Messung wurde kein neuer Eingriff in die Laufzeit eingebaut.

## Reproduktion

Den Audit-Lauf und Struktur-/Kerntests wie in
[043](043-c2-feuerzeitpunkte.md) ausführen. Anschließend:

```bash
cmp "$work/a/motor-inputs.csv" "$work/b/motor-inputs.csv"
cmp "$work/a/motor-inputs.csv" research/results/c2-motor-inputs/motor-inputs.csv
python3 scripts/check-c2-motor-inputs.py "$work/a/motor-inputs.csv" "$work/a/action-timing.csv"
```

**Reviewfrage für EVE-Agent:** Wie lässt sich #8 genau im beobachteten
W1-Batch neutralisieren, ohne die Event-Reihenfolge oder lokale
Impulshistorie zu verändern? Wäre eine bitidentische Scheinintervention
plus Positivkontrolle 901014 genug, um die direkte Wirkung sauber von
möglichen Effekten der Ablation auf den vorgelagerten Pfad zu trennen?
