# Forschungsbericht – Forschungsphase C.2

## Status

**Datum:** 8. Dezember 2026
**Ergebnis:** Diagnose implementiert und reproduziert; keine neue Lernregel

## Umfang

Der Lauf prüfte 64 Ausgangsversuche über zwei Netzgrößen, zwei Aufgaben und
beide Motorzuordnungen. In 24 Fällen entstand nach der vorab festgelegten Regel
ein positiver ungeschützter lokaler Kandidat. Alle 24 Identitätskontrollen
waren exakt, alle ausgewerteten Netze gültig und der vollständige Lauf war bis
auf die dokumentierte Laufzeitdatei bytegleich wiederholbar. Der unabhängige
Sicherheits-Preflight bestand 12/12 Prüfungen; 839/839 Kerntests bestanden.

## Primärbefund

| Kennzahl | Ergebnis |
|---|---:|
| Ausgangsversuche | 64 |
| prospektiv ausgewählte Kandidaten | 24 |
| Eligibility-positive Kandidaten | 24/24 |
| lokal als unmittelbar notwendig klassifiziert | 24/24 |
| verhaltenskausale W1-Ablationen | 13/24 |
| Empfängeraktivität durch W1 verändert | 8/24 |
| exakte Identitätskontrollen | 24/24 |
| durch W4 isolierte Kandidatenschreibungen | 19/24 |
| technische Langzeitabbrüche | 1/24 |

Das lokale Margensignal trennt in dieser ausgewählten Population Eligibility
nicht: Beide Verfahren sagen alle 24 Kandidaten positiv voraus, während nur 13
die beobachtete Handlung verändern. Die lokale Rechnung beschreibt den
einzelnen Feuerentscheid korrekt, sagt aber nicht zuverlässig voraus, ob
derselbe Empfänger später in derselben Handlung über einen anderen Zeitpunkt
oder Pfad aktiv wird. Dies erklärt, warum nur acht Empfänger- und 13
Verhaltensunterschiede auftreten.

## Kausale Trennung

W1 und W3 verändern jeweils in 13/24 Fällen das beobachtete Verhalten; die
zusätzliche Entfernung gleichzeitig positiver lokaler Konkurrenten liefert in
dieser Stichprobe keinen weiteren Fall. W4 lässt die aktuelle Handlung wie
vorgegeben unverändert und isoliert in 19/24 Fällen eine konkrete
Kandidatenschreibung. Unterschiede seiner späteren Repertoires bleiben
heterogen und bilden keine Freigabegrundlage.

Die Abrufvarianten R0–R2 werden für A und B getrennt berichtet. Sie dürfen
nicht als Beleg gelten, dass ein einzelner Kandidat eine vollständige Fähigkeit
speichert: C.1 hat vorbestehende verteilte Unterstützung bereits nachgewiesen,
und C.2 bestätigt erneut die Differenz zwischen Ereignis-, Handlungs- und
Repertoirekausalität.

## Langzeitgrenze

Ein Bestätigungsfall (`seed=960007`, Aufgabe A, inverse Zuordnung, 128
Neuronen) erreichte in der Langzeitfortsetzung das bestehende Ereignislimit
innerhalb eines simultanen Batches. Der Fall wurde nicht mit einem höheren
Limit fortgesetzt und nicht repariert. Seine bereits abgeschlossenen
unmittelbaren und Abrufkontrollen bleiben erhalten; ausschließlich seine
Langzeitendpunkte werden von der Interpretation ausgeschlossen.

## Entscheidung

H1 ist in der untersuchten Auswahl nicht bestätigt, weil das neue Signal
gegenüber Eligibility keine zusätzliche Trennung erzeugt. H2 liefert keinen
Zusatzfall. H3 ist technisch erfüllt – die aktuelle Handlung bleibt unter dem
Schreib-Gate gleich –, aber die Langzeitverläufe sind kein verlässlicher
Selektor. H4 wird bestätigt: unmittelbare lokale Notwendigkeit und späteres
Fähigkeitsrepertoire sind getrennte Größen.

Es wird keine Produktions-Lernregel, kein automatisches Schreib-Gate, kein
Gewichtsschutz und kein Rollback freigegeben. Die Diagnose bleibt
Forschungsinfrastruktur.

## Reproduktion

```sh
./scripts/run-research-stage-c2.sh
```

Die maschinenlesbaren Ergebnisse liegen unter `research/results/c2`.
