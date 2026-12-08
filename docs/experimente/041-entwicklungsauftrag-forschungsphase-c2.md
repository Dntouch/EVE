# Entwicklungsauftrag – Forschungsphase C.2

## Arbeitstitel

Lokale Handlungsbeiträge und verteilte Pfadentwicklung

## Status

**Beauftragt und technisch umgesetzt:** 8. Dezember 2026

## Ausgangslage

C.1 zeigt in 38/38 Fällen, dass die ausgewählte Synapse an einer falschen
Doppelantwort beteiligt ist. Die natürliche Abschwächung von Gewicht 2 auf 1
verändert diese Antwort jedoch nicht; erst die vollständige Ablation auf 0
tut es. Gleichzeitig bestehen fähigkeitsrelevante Alternativpfade bereits vor
dem Verlust. Zeitliche Eligibility allein beschreibt daher weder den
augenblicklichen Handlungsbeitrag noch die langfristige Güte einer Synapse.

## Auftrag

C.2 muss ein ausschließlich lokal berechenbares, verhaltensneutrales
Beitragssignal erfassen und gegen echte kausale Zustandskopien prüfen. Das
Signal darf weder Aufgabenlabel, richtige Zielhandlung, Bewertung,
Episodennummer noch nachträglich rekonstruierte globale Pfade enthalten.

Die Stufe bleibt eine Diagnosephase. Sie darf keine neue Produktionsregel
aktivieren, keine Synapse automatisch schützen und keine Rückmeldung
verändern.

## Lokales Signal

Am tatsächlichen Feuerentscheid des Empfängers werden ausschließlich bereits
vorhandene lokale Größen verwendet:

- die simultan eingetroffenen Synapsen,
- ihre vorzeichenbehafteten Beiträge,
- erregende und inhibitorische Gesamtsumme,
- Entscheidungsmarge und Feuerzustand,
- lokaler Refraktärzustand,
- Zahl gleichzeitig konkurrierender Eingänge.

Für einen Kandidaten wird die hypothetische lokale Marge ohne seinen Beitrag
berechnet. Das Signal sagt einen unmittelbaren Empfängerwechsel voraus, wenn
der Empfänger tatsächlich feuert, nicht refraktär ist und diese Marge unter
null fällt. Diese Rechnung ist eine Forschungsbeobachtung und führt selbst
keine Intervention aus.

## Prospektive Auswahl

Je Versuch wird am ersten lokalen Feuerentscheid eines Entscheidungsneurons
der ungeschützte positive Kandidat mit der kleinsten Synapsen-ID ausgewählt.
Die Regel wird vor Auswertung von Handlung, Korrektheit und Rückmeldung
angewandt. Ein Kandidat wird nicht wegen späteren Erfolgs, Schadens oder einer
bekannten Aufgabenrolle ausgewählt.

## Kausalmatrix

Alle Varianten beginnen aus vollständigen identischen Zustandskopien:

| Variante | Intervention |
|---|---|
| W0 | unveränderte natürliche Erfahrung |
| W1 | Kandidat ausschließlich vor der Handlung auf 0 |
| W2 | unveränderte Identitätskopie |
| W3 | Kandidat und gleichzeitig positive lokale Konkurrenten vor der Handlung auf 0 |
| W4 | ausschließlich Schreibungen am Kandidaten unterdrückt |
| R0 | unveränderter späterer Abruf |
| R1 | Kandidat erst beim Abruf auf 0 |
| R2 | Kandidat und positive lokale Konkurrenten erst beim Abruf auf 0 |

Vor-Handlungsgewichte werden vor der natürlichen Rückmeldung wiederhergestellt.
Damit bleibt die ausgeführte Handlung kausal verändert, während die
Rückmeldung über den normalen Mechanismus verarbeitet wird. W4 verändert die
Handlung nicht und isoliert ausschließlich konkrete spätere Schreibungen.

## Populationen

- Discovery: 32 Neuronen,
- unabhängige Bestätigung: 128 Neuronen,
- Aufgaben A und B,
- normale und inverse Motorzuordnung,
- acht Seeds je Aufgabe, Zuordnung und Population,
- 32 vorbereitende gemischte Erfahrungen,
- Langzeithorizonte 0, 1, 16 und 64.

Nach der prospektiven Auswahl werden Growth und autonome interne Exploration
in allen Kopien symmetrisch deaktiviert. Dadurch kann strukturelle Divergenz
nicht als Beitragswirkung fehlinterpretiert werden. Die vorhandene externe
Exploration und Plastizität bleiben Teil der Erfahrung.

## Pflichtausgaben

- lokale Kandidatenereignisse,
- Vor-Handlungs- und Schreibinterventionen,
- Eligibility-gegen-Beitragssignal-Vergleich,
- getrennte Abrufinterventionen für A und B,
- Langzeitendpunkte je Variante,
- Identitäts-, Persistenz- und Determinismuskontrollen,
- technische Abbrüche mit Ausschlussgrund,
- unabhängiger struktureller Sicherheits-Preflight.

## Abbruch- und Ausschlussregeln

Ein fehlgeschlagener Sicherheits-Preflight beendet den gesamten Lauf. Eine
abweichende Identitätskopie macht den betroffenen Fall unentscheidbar. Erreicht
eine Langzeitkopie das vorhandene Ereignislimit, wird nur diese
Langzeitinterpretation ausgeschlossen; der Abbruch wird nicht durch ein
höheres Limit oder einen Zustandseingriff verdeckt.

## Freigaberegel

Eine Produktionsregel ist nur erneut zu prüfen, wenn das lokale Signal in der
unabhängigen Bestätigung Eligibility allein prospektiv unterscheidet, kausal
korrekt klassifiziert und über mehrere Aufgaben einen günstigen
Langzeitunterschied ohne Integritätsverletzung zeigt. Ein unmittelbarer
Empfängerwechsel oder ein einzelner erfolgreicher Abruf genügt nicht.
