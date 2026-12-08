# Präregistrierter Versuchsplan – Forschungsphase C.2

## Status und Geltung

**Festgelegt:** 8. Dezember 2026

Dieser Plan operationalisiert den C.2-Entwicklungsauftrag. Die
maschinenlesbare Fassung wird bei jedem Lauf als
`preregistered-protocol.csv` ausgegeben.

## Leitfrage

Bildet die ausschließlich lokale kontrafaktische Entscheidungsmarge den
kausalen Beitrag eines Kandidaten zur ausgeführten Handlung besser ab als das
bloße Vorhandensein zeitlicher Eligibility, und führt ihre diagnostische
Trennung zu erklärbaren Unterschieden verteilter Fähigkeiten?

## Hypothesen

- **H1 – Ereignisbeitrag:** Ein als lokal notwendig klassifizierter positiver
  Kandidat verändert bei W1 häufiger den Empfänger oder das Verhalten als
  Eligibility-positive Kandidaten ohne diesen Befund.
- **H2 – Redundanz:** W3 verändert mehr Entscheidungen als W1, wenn mehrere
  positive lokale Beiträge dieselbe Entscheidung tragen.
- **H3 – Schreib-/Handlungstrennung:** W4 lässt die aktuelle Handlung
  unverändert, kann aber spätere Trajektorien von W0 trennen.
- **H4 – Fähigkeitsmaßstab:** Ein lokaler unmittelbarer Effekt sagt nicht
  automatisch einen besseren Repertoire-Endpunkt nach 64 Erfahrungen voraus.

Die Nullbefunde sind gleichwertige Ergebnisse. Keine Hypothese autorisiert
vorab eine neue Lernregel.

## Stichprobe

| Population | Netzgröße | Aufgaben | Zuordnungen | Seeds je Zelle |
|---|---:|---|---|---:|
| Discovery | 32 | A, B | normal, invers | 8 |
| Bestätigung | 128 | A, B | normal, invers | 8 |

Damit entstehen 64 Ausgangsversuche. Fälle ohne positiven ungeschützten
Kandidaten bleiben im Nenner und werden nicht durch nachträgliche Auswahl
ersetzt.

## Auswahlzeitpunkt

Nach 32 gemischten Erfahrungen wird genau eine weitere Aufgabenhandlung aus
einer unveränderten Kopie beobachtet. Am ersten Feuerentscheid eines
Entscheidungsneurons wird nach der vorab festgelegten ID-Regel ausgewählt. Die
spätere Korrektheit, Modulation und Gewichtsänderung sind zu diesem Zeitpunkt
keine Auswahlmerkmale.

## Zielgrößen

### Primär

- Änderung der ausgeführten Handlung unter W1 gegenüber W0,
- Änderung der Aktivität des ausgewählten Empfängers,
- Treffer und Fehler von Eligibility-Prädiktion und lokalem Beitragssignal,
- exakte Gleichheit W0/W2.

### Sekundär

- Unterschied W1/W3 als Redundanzhinweis,
- konkret unterdrückte Kandidatenschreibungen in W4,
- getrenntes A/B-Repertoire bei 0, 1, 16 und 64 Folgeerfahrungen,
- R0/R1/R2-Unterschiede beim späteren Abruf,
- Ressourcen, Persistenz und technische Abbrüche.

## Bewertungsregeln

`behavior_causal` ist wahr, wenn sich frühe oder finale Motoraktivität oder
Aufgabenkorrektheit zwischen W0 und W1 unterscheidet. `receiver_causal` wird
separat berichtet. Eine Eligibility-Prädiktion liegt nur vor, wenn der
Kandidat im lokalen Eligibility-Snapshot des Feuerentscheids enthalten ist.
Das Beitragssignal verwendet ausschließlich die lokale kontrafaktische Marge.

Es gibt keine nachträgliche Zusammenlegung von Empfänger-, Handlungs- und
Langzeitkausalität zu einer Erfolgszahl.

## Integrität und Reproduktion

Vor jedem C.2-Lauf müssen in dieser Reihenfolge bestehen:

1. zwölf Prüfungen des unabhängigen strukturellen Sicherheits-Preflights,
2. sämtliche Kerntests,
3. ein vollständiger C.2-Lauf,
4. ein bytegleicher Wiederholungslauf aller zustandsabhängigen Ergebnisdateien.

Laufzeitwerte sind von der Bytegleichheitsprüfung ausgenommen. Der lokale
Diagnosewert wird nicht persistiert; vollständige neuronale Zustände und
ausstehende Ereignisse müssen dennoch identisch fortsetzbar bleiben.

## Vorab festgelegte Schlussfolgerungen

- Ist das neue Signal nicht trennschärfer als Eligibility, wird keine lokale
  Schreib- oder Schutzregel freigegeben.
- Trennt es den unmittelbaren Empfänger, aber nicht Handlung oder Repertoire,
  bleibt es Diagnostik.
- Heterogene Langzeitergebnisse erlauben keine Mittelwert-Freigabe.
- Technische Abbrüche werden gezählt und aus der betroffenen
  Langzeitinterpretation ausgeschlossen, nicht imputiert.
