# C.2: Ein Impuls kam an, aber zu spät für die Auswahl

057 endet an der Spurbildung. Die archivierten Ereignisse lassen
sich bis zum ersten anschließenden positiven Modulationsimpuls
weiterverfolgen. In **allen vier** Fenstern kam derselbe verstärkte
Eingang am selben Tick erneut an, **nach** der Spurbildung, aber
**vor** der positiven Modulation. Keine zweite G3-Spur wurde am
selben Empfänger dazwischen aufgebaut.

| Seed | Kante | Spurbildung → Eingang → positive Modulation |
| --- | ---: | --- |
| 2720320 | 51 | 528 → 531 → 550 |
| 2740320 | 48 | 212 → 216 → 230 |
| 2745323 | 48 | 212 → 216 → 229 |
| 2745323 | 49 | 439 → 443 → 462 |

Es fehlte also nicht schlicht ein weiterer Impuls. Er kam für
die bereits feststehende Kandidatenliste zu spät. Die zeitliche
Abfolge allein ist aber noch kein Test einer Intervention.

## Isolierte Timing-Kontrolle

Ein separates kleines, vorbereitetes Netz verwendet dieselbe
`active_phase`-Auswahl, `g3_recent`, Schwelle 2 und ein
Ausgangsgewicht von 1 für die untersuchte Kante. Ein fest
geschützter Auslöser mit Gewicht 2 erzeugt in jedem Arm genau
eine Spur. Ein Eingang über die untersuchte Kante kommt
am selben Tick entweder unmittelbar vor oder nach dem
Auslöser. Anzahl und Stärke der Eingänge bleiben gleich.
Jede Reihenfolge wird einmal mit positiver und einmal mit
neutraler Modulation geprüft. Alle vier Abläufe werden unverändert
wiederholt, mit identischem Zustandsfingerabdruck je Arm.

| Eingang über die Kante | Modulation | Kante in der Spur | Gemessene 1→2-Schreibvorgänge |
| --- | --- | --- | ---: |
| nach Spurbildung | neutral | nein | 0 |
| nach Spurbildung | positiv | nein | 0 |
| vor Spurbildung | neutral | ja | 0 |
| vor Spurbildung | positiv | ja | 1 |

Das zeigt, dass die Reihenfolge **in dieser isolierten Kontrolle**
zwischen „ausgewählt und gestärkt“ und „nicht ausgewählt“ entscheidet,
ohne zusätzliche Impulse oder geänderte Lernregel. Die Umordnung
ändert die lokale Membranentwicklung, was zur Kontrolle gehört.
Sie beweist nicht, dass die gleiche Änderung in den vollständigen
Seed-Replays das Verhalten verbessert oder dort zwingend zu 1→2
führt. Aufgabenleistung wurde hier nicht gemessen.

## Reproduktion

```sh
python3 scripts/check-c2-fresh-capture-order.py
cmake -S . -B /pfad/auf/ssd/build -DCMAKE_BUILD_TYPE=Release
cmake --build /pfad/auf/ssd/build --target eve_research_c2_capture_order -j 4
/pfad/auf/ssd/build/eve_research_c2_capture_order
```

Ausgabe: `research/results/c2/fresh-capture-order/controlled.csv`.

