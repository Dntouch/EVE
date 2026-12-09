# C.2: Die Gewichte der ursprünglichen Kanten tragen die Treffer

Alle 32 trainierten Endzustände aus 069 werden als frische Instanzen
rekonstruiert. Jede Q/R-Probe erhält wieder eine eigene Kopie, ohne
externen Hilfsimpuls, Feedback, Wachstum oder Plastizitätsschreibungen.
Die Schwellen bleiben unverändert.

Der Gewichtsvergleich ist vollständig gekreuzt: ursprüngliche Kanten
mit trainierten oder ihren individuellen Startgewichten, gewachsene
Kanten mit trainierten Gewichten oder 0. Die Kantenreihenfolge,
Kanten-IDs, Wirkung und Kantenschutz bleiben im Gewichtsvergleich
erhalten. Als gesonderte Strukturkontrolle werden die gewachsenen
Kanten in einer frischen Instanz tatsächlich weggelassen; alle
ursprünglichen Kanten behalten ihre IDs.

| Frische Kopie | Archivplan | Ausgeglichen |
| --- | ---: | ---: |
| Alle Gewichte trainiert | 6 / 32 | 23 / 32 |
| Nur ursprüngliche Kanten auf Startgewicht | 0 / 32 | 0 / 32 |
| Nur gewachsene Kanten auf 0 | 6 / 32 | 23 / 32 |
| Ursprüngliche auf Startgewicht, gewachsene auf 0 | 0 / 32 | 0 / 32 |
| Gewachsene Kanten fortgelassen, alte Gewichte trainiert | 6 / 32 | 23 / 32 |
| Gewachsene fortgelassen, alte Gewichte auf Startwert | 0 / 32 | 0 / 32 |

Nullsetzen und tatsächliches Fortlassen liefern paarweise dieselben
frühen und späten Motorantworten, auch nach Zurücksetzen der
ursprünglichen Gewichte. Mit trainierten ursprünglichen Gewichten
bleiben die Antworten bei maskierten oder fortgelassenen neuen Kanten
in **jeder** der 64 Kombinationen identisch zum trainierten statischen
Graphen. Ein separates Alters-/Herkunftsfeld gibt es in
`eve::neural::Synapse` nicht; „ursprünglich“ und „gewachsen“ bezeichnen
hier die IDs vor bzw. nach Beginn des Trainings.

**Schluss:** In dieser Stichprobe tragen Änderungen der Gewichte
ursprünglicher Kanten die in frischen Kopien beobachteten Treffer.
Aktuelle Beiträge gewachsener Kanten oder ihre bloße Präsenz sind
zur Abfrage nicht nötig. Das zeigt **nicht**, dass Wachstum beim
Training unwichtig war oder einzelne ursprüngliche Kanten isoliert
hinreichend sind. Welche Gewichtsfamilien und welche Kombinationen
die Antwort tragen, bleibt eine getrennte Frage.

## Reproduktion

CMake-Ziel `eve_research_c2_balanced_explorer`. Zwei Läufe lieferten
byte-identische Dateien; 066 und der unveränderte 069-Modus wurden
byte-genau reproduziert. 839 Kernprüfungen und 12 Strukturprüfungen
bestanden.

```sh
./eve_research_c2_balanced_explorer /path/to/scratch/report --ablation-audit
diff -u research/results/c2/balanced-explorer-weight-ablation/graph-probes.csv /path/to/scratch/report/graph-probes.csv
```
