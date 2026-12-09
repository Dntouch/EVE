# C.2: Die Q/R-Asymmetrie folgt der Trainingsreihenfolge

Explorativer Reihenfolgenvergleich auf den 64 Seeds aus 072. Je
Startzustand und externer Explorationsplan vier Antworten auf die
gleiche Aufgabe: ursprüngliche Reihenfolge Q,R; nur das mittlere
Paar an nullbasierten Positionen 6/7 tauschen; nur das letzte Paar
14/15 tauschen; jedes Paar zu R,Q umdrehen. Beim Tausch wandert die
externe A/B-Zuteilung **mit der Reizidentität und deren Vorkommen**,
nicht mit der Position. Dadurch hat jeder Reiz für jeden Seed in
allen vier Varianten dieselben Angebote. Tatsächliche Zustellung
bleibt abhängig vom Motorverhalten. Wachstum und interne Exploration
bleiben aus. Die Q/R-Endtests nach 16 Episoden sind getrennte Kopien
ohne Hilfsimpuls, Feedback, Schreiben und mit Membran 0.

| Reihenfolge | Q Archiv → ausgeglichen (von 64) | R Archiv → ausgeglichen (von 64) |
| --- | ---: | ---: |
| Original | 0 → 51 (+51) | 32 → 40 (+8) |
| Nur mittleres Paar getauscht | 0 → 35 (+35) | 32 → 39 (+7) |
| Nur letztes Paar getauscht | 32 → 47 (+15) | 32 → 23 (−9) |
| Jedes Paar umgedreht | 32 → 36 (+4) | 0 → 44 (+44) |

Ein vollständiger Wechsel verschiebt den größeren Gewinn von Q
zu R. Die Asymmetrie ist damit nicht allein durch eine feste
Q-Identität bestimmt. Eine reine Letzter-Reiz-Erklärung passt
ebenfalls nicht: Der mittlere Tausch ändert den Q-Vorsprung trotz
unveränderter Schlussreihenfolge; beim letzten Tausch ergibt sich
ein anderes Muster als beim vollständigen Wechsel, obwohl zuletzt
jeweils Q kommt. Der Archivreferenzplan reagiert selbst stark auf
die Reihenfolge. Die absoluten Treffer und die gepaarten Gewinne/
Verluste sind daher informativer als nur der Nettoabstand.

Die Originalvariante reproduziert sämtliche Trainingszeilen und
Proben aus 072. Die Gegenprobe ist eine gezielte Untersuchung auf
derselben Kohorte, **keine** neue unabhängige Replikation und kein
Nachweis, welche einzelne Zustands- oder Gewichtsänderung die
Reihenfolgenwirkung hervorruft. Die Zuteilung bleibt fest, nicht
ihre zustandsabhängige Ausführung.

## Reproduktion

CMake-Ziel `eve_research_c2_growth_training`. Zwei Läufe lieferten
byte-identische Dateien; 072 lief im ursprünglichen Modus byte-genau.
839 Kernprüfungen und 12 Strukturprüfungen bestanden.

```sh
./eve_research_c2_growth_training /path/to/scratch/report --order-audit
python3 scripts/check-c2-pair-order.py /path/to/scratch/report
```
