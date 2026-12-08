# C.2-Folgeversuch: lokale Abwertung in gematchten Lernzuständen

## Frage und Versuchsgrenzen

Gilt der in [045](045-c1-abwertung-gegenprobe.md) beobachtete unmittelbare Verlust
der Funktion auch zu späteren Zeitpunkten? Und ändert sich dabei die tatsächlich
abgelesene Handlung? Die beiden Fragen sind nicht äquivalent. Der Versuch
integriert keine Lernregel, keinen Gewichtsschutz und keine Bedeutungszuordnung.

Der Replay-Satz wird aus den 38 Fällen des archivierten C.1-Langzeitberichts
gebildet. Das ist eine retrospektive Diagnose einer ausgewählten Stichprobe,
keine populationsweite Häufigkeitsschätzung oder ein neuer Holdout. W0 ist die
natürliche Trajektorie, W1 eine separate Trajektorie ohne die erste kritische
Abwertung. Der ursprüngliche Eingang und die übrigen Eingänge desselben
Empfängers bleiben getrennte Auswertungsgruppen. Ein anderer Eingang ist kein
Ersatz für einen fehlenden ursprünglichen Fall. Zulässig sind nur unveränderte
Checkpoints mit exzitatorischem Gewicht 2 und nachgewiesener direkter Funktion.

## Methode und Gegenprüfung

- Die reguläre Erfahrung läuft wie in C.1 weiter. Gemessen wird in getrennten
  Kopien ohne neue Rückmeldung, Strukturwachstum oder autonome interne
  Exploration; die bereits vorhandene, explizite motorische Exploration des
  C.1-Paradigmas bleibt für die nächste Handlung erhalten.
- Vergleichswelten: unveränderte Referenz, Scheinänderung 2→2, gezielte
  Abwertung 2→1 und Nullablation 2→0 als stärkerer Eingriff. Alle Kopien
  müssen mit dem Fingerabdruck desselben Zustands beginnen. Referenz und
  Scheinänderung müssen zusätzlich nach dem Versuch identische Fingerabdrücke
  und dieselbe simulierte Ereignisspur aufweisen.
- In Schritt 128 gibt es eine zusätzliche 2×2-Gegenprobe: Die vor dem
  Eingriff isoliert funktionsfähigen alternativen Eingänge am selben
  Empfänger werden als feste Menge gewählt. Die Menge wird mit und ohne
  Abwertung ausgeschaltet. Wir werten eine rein gemeinsame Verhaltensänderung
  getrennt von einer rein gemeinsamen Empfängeränderung aus.
- **EVEs Gegenprüfung:** Identität der Kopien nicht nur voraussetzen; das
  Vorkommen weiterer funktionsfähiger Eingänge ist kein Nachweis ihrer
  Nutzung als Ersatz. Beides ist nun explizit geprüft. Den vorgeschlagenen
  Rückschluss auf eine veränderte Gewichtsskala übernehmen wir nicht:
  Die Eingangswerte sind die unverändert gespeicherten Ganzzahlen, und der
  experimentelle Setter schreibt genau ein einzelnes Gewicht zu. Es findet
  bei der Intervention weder eine Umrechnung noch eine Neuetikettierung
  statt. Kein beobachteter Effekt wird hier als dauerhaftes Vergessen gewertet.

## Ergebnisse

Alle 38 Archivfälle wurden erneut gerechnet. Die Ausgangsdaten werden in den fünf
bestehenden C.1-Tabellen separat verglichen. 839 Kernprüfungen und 12
Strukturprüfungen bestanden.

**Ursprünglicher Eingang:** In Schritt 128 waren es **0/38** zulässige
Ausgangszustände, sowohl in W0 als auch W1. Es gibt dort folglich keinen
gematchten Abwertungsvergleich für den ursprünglichen Eingang. Vor der
kritischen Erfahrung (W0/0) waren 38/38 zulässig; 2→1 beseitigte
die isolierte direkte Funktion in 38 Fällen, änderte aber
die nächste Handlung in 0. Die stärkere Nullung
änderte die Handlung dagegen in 38 Fällen.

**Andere Eingänge am ursprünglichen Empfänger, Schritt 128:**

| Verlauf | Zustände mit geeigneten Kandidaten / 38 | Kandidaten | 2→1: direkte Funktion verloren | 2→1: Handlung anders | 2→0: Handlung anders | Kombiniert: nur gemeinsam Handlung anders / geprüft |
|---|---:|---:|---:|---:|---:|---:|
| W0 | 38/38 | 63 | 63 | 0 | 0 | 0/63 |
| W1 | 38/38 | 61 | 61 | 6 | 0 | 0/49 |

In W1 änderte die Abwertung bei 6/61 Kandidaten zwar die nächste Handlung,
aber in keinem Fall deren Korrektheit. Die Nullung änderte die Handlung bei
keinem dieser 61 Kandidaten. Der stärkere Eingriff ist deshalb kein Proxy
für die Teilabschwächung. Bei den insgesamt 112 kombinierten Proben ließ
sich weder eine ausschließlich gemeinsame Handlungsänderung noch eine
ausschließlich gemeinsame Empfängeränderung nachweisen. Das ist kein Beweis,
dass das übrige Netz nicht kompensiert.

Die Kandidatenzeilen sind keine unabhängigen Wiederholungen. Die kombinierte
Probe prüft nur die vorher isoliert funktionsfähigen Eingänge desselben
Empfängers. Ein erhaltener oder gemeinsam veränderter Ausgang erlaubt keine
Aussage über Pfade zu anderen Empfängern, dauerhaften Verlust oder Entstehung
eines alternativen Pfades.

Rohdaten: [gematchte Einzelmessungen](../../research/results/c2/matched-checkpoints/c2-matched-checkpoints.csv.gz),
[Zusammenfassung](../../research/results/c2/matched-checkpoints/summary.csv).

Nächster Versuch: die tatsächlich am Motor ankommenden Impulse kausal trennen;
erst danach gezielt Wiederabruf und Wiedererwerb in einem neuen Kontext messen.

## Wiederholung

```bash
set -e
ulimit -c 0
work=$(mktemp -d "$HOME/.cache/eve-c2-replay.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export TMPDIR="$work"
make -j2 BUILD_DIR="$work/build" "$work/build/eve_research_stage_c1" \
    "$work/build/eve_tests" "$work/build/eve_structural_safety_preflight"
"$work/build/eve_structural_safety_preflight" "$work/preflight.csv"
"$work/build/eve_tests"
"$work/build/eve_research_stage_c1" "$work/replay" 64 both 0 10 1 \
    matched-checkpoints research/results/c2/matched-checkpoints/c1-replay-seeds.txt
python3 scripts/check-c1-attenuation.py research/results/c1/method-correction "$work/replay"
python3 scripts/summarize-c2-matched-checkpoints.py \
    "$work/replay/additional-probes/c2-matched-checkpoints.csv" > "$work/summary.csv"
diff -u research/results/c2/matched-checkpoints/summary.csv "$work/summary.csv"
```
