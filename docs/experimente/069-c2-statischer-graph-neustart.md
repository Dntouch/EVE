# C.2: Die trainierte statische Netzstruktur reicht für den beobachteten Treffervorteil

Alle 32 Endzustände aus 066–068 (16 Seeds, zwei Trainingspläne)
werden erneut deterministisch aufgebaut. In jeder Variante werden
Q und R in separaten Kopien geprüft, ohne Hilfsimpuls, Feedback,
weiteres Wachstum oder Plastizitätsschreibungen.

- **Trainiert:** unveränderter Trainingsendzustand als Referenz.
- **Vollzustandskontrolle:** Trainierten Zustand mit der vorhandenen
  Persistenz speichern und wieder laden. Der vollständige
  Fingerprint muss stimmen; das prüft den Kopierweg einschließlich
  der transienten Felder.
- **Trainiert, Membran 0:** Vergleich mit 068, nur Membran gelöscht.
- **Frischer Graph:** Startkonfiguration und Seed wie im Training,
  aber neuer Lauf. Kanten nach ID rekonstruiert; Endpunkte,
  Verbindungslisten samt Reihenfolge, Gewichte, Wirkung,
  Kantenschutz und feste Schwellen einzeln gegen das Original
  geprüft. Membran, lokaler Ereignisspeicher, Aktivität der
  Synapsen und Eligibility sind leer.
- **Frischer Graph, zeitlich angeglichen:** dieselbe Rekonstruktion,
  mit Simulationsuhr auf Trainingsende gesetzt. Das verarbeitet
  keine Agenda-Ereignisse und prüft, ob der Uhrstand relevant ist.

| Zustand vor der Probe | Archivplan | Ausgeglichen |
| --- | ---: | ---: |
| Trainiert | 6 / 32 | 14 / 32 |
| Vollzustandskontrolle | 6 / 32 | 14 / 32 |
| Trainiert, Membran 0 | 6 / 32 | 23 / 32 |
| Frischer Graph | 6 / 32 | 23 / 32 |
| Frischer Graph, zeitlich angeglichen | 6 / 32 | 23 / 32 |

Die Vollzustandskontrolle stimmt für alle 64 Seed/Reiz/Plan-Kombinationen
mit der trainierten Referenz überein. Beide frischen Graphvarianten
reproduzieren für alle 64 Kombinationen die **einzelnen** frühen und
späten Motorantworten (und Treffer) der trainierten Kopie ohne
Restmembran, nicht nur deren Trefferzahl.

**Schluss:** In dieser Stichprobe genügt die rekonstruierte statische
Netzstruktur mit den trainierten Gewichten und festen Schwellen in
derselben C.1-Konfiguration. Andere hier weggelassene Zustandsanteile
sind für diese Antworten nicht erforderlich. Das ist keine
Empfehlung, die Felder in der laufenden Lernphase zu entfernen.
Der Versuch trennt noch nicht gelernte Gewichte an ursprünglichen
Kanten von Beiträgen gewachsener Kanten. Auch die Zahl korrekter
Antworten ist kein Beleg für neue, unabhängige Seeds.

## Reproduktion

CMake-Ziel `eve_research_c2_balanced_explorer`. Zwei Läufe lieferten
byte-identische CSVs; 066–068 sind unverändert reproduzierbar.
Die binären Vollzustandskopien sind nur temporär. 839 Kernprüfungen
und 12 Strukturprüfungen bestanden.

```sh
./eve_research_c2_balanced_explorer /path/to/scratch/report --graph-audit
diff -u research/results/c2/balanced-explorer-static-graph/graph-probes.csv /path/to/scratch/report/graph-probes.csv
```
