# C.2: Warum die beobachtete erneute Auswahl mit negativem Feedback zusammentraf

Archivierte Ereignisse der 16 festgelegten Seeds aus 050–057, jeweils 16
Episoden. Keine neue Stichprobe, kein Eingriff am Netz, keine Änderung der
Lernregel.

## Befund

Bei 30 Kombinationen aus Spurbildung und einer bereits auf Gewicht 1
stehenden Wachstumskante am Empfänger war die Kante in 16 Fällen aktiv
und ausgewählt (sechs unterschiedliche Kanten), sonst weder aktiv noch
ausgewählt. Alle 16 ausgewählten Spuren wurden bei neun verschiedenen
negativen Kontakten in acht Seed-Episoden verbraucht. An jedem dieser
Kontakte wurde die zugehörige Kante tatsächlich von 1 auf 0 gesetzt.
Mehrere Spuren können beim selben Kontakt verbraucht werden. Die 72
protokollierten positiven Kante–Kontakt-Paare verteilen sich auf 16 andere
Seed-Episoden, ohne Auswertung einer Kante bei Gewicht 1 (054).

**In allen acht negativen Seed-Episoden feuerte ein Motor bereits vor dem
zweiten Reiz.** In vier davon feuerte ab dem zweiten Reiz sogar ausschließlich
der richtige Motor. B511 bewertet trotzdem negativ: Laut
`b511_episode_success` disqualifiziert jedes frühe Motorfeuer; erst dann
zählt die spätere Einzelantwort. Bei den beobachteten positiven Episoden
gab es kein frühes Motorfeuer, und später feuerte ausschließlich der
Zielmotor. Die Fallgruppen sind nach beobachtetem Feedback ausgewählt und
keine unabhängigen Stichproben.

### Beispiel: Seed 2720320, Kante 51 (Empfänger 5)

- Episode 12 (nullbasiert), P→Q, Ziel A. Kein früher Motor, danach A.
  Spurbildung 528 ohne Kante 51, deren Eingang 531, positiver Kontakt 550.
- Episode 13, P→R, Ziel B. Motor B feuert bereits vor R (Ereignis 576),
  danach erneut (604). Kante 51 ist bei 570 und 597 ausgewählt. Beide
  Spuren werden bei 612 verbraucht; ein negativer Schreibvorgang setzt 1→0.

Das erklärt die **Bewertung** in diesen Episoden. Es zeigt weder, dass
Gewicht 1 generell nicht erneut eingefangen werden kann, noch, dass die
beobachtete Kante das frühe Feuer verursacht hat. Aus der isolierten
Timing-Kontrolle in 058 folgt auch nicht, dass eine solche Verstärkung den
Versuch besser lösen würde. Eine Gegenprobe muss frühes Motorfeuer von
spätem richtigem Feuer trennen und darf nicht einfach Feedback umetikettieren.

## Reproduktion

Vom Repository aus:

```sh
python3 scripts/check-c2-fresh-feedback-outcomes.py | diff -u \
  research/results/c2/fresh-feedback-outcomes/episodes.csv -
```

Der Join rekonstruiert das Gewicht aus dem letzten angewandten
Schreibvorgang vor der Spurbildung und identifiziert den Verbrauch über
Seed, Empfänger und Spurgeneration. Negative Kontakte sind Ereignisse
mit beobachtetem 1→0 auf einer ausgewählten Kante; es ist keine Zählung
aller negativen Modulationen. Die motorische Antwort wird anhand der
Feuerereignisse vor der Modulation an den bekannten Schaltkreis-IDs und
an der Reihenfolge relativ zum zweiten Reiz abgelesen. Die Zielseite
stammt aus der Versuchsbelegung, nicht aus dem Feedback.
