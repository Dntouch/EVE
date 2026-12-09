# C.2: Neue Reize gelernt, alte Antworten nicht durchgehend behalten

## Versuch

32 neue Start-Seeds, je 16 normale und inverse Zuordnungen.
32 Trainingsslots nur P→Q und P→R, danach aus demselben
Seed-spezifischen Checkpoint drei Arme bis Slot 128:

1. **Gemischt:** P→Q, P→R, S→T, U→V im Wechsel.
2. **Pausenkontrolle:** dieselben alten Reize mit denselben
   externen A/B-Angeboten; Slots für neue Reize bleiben reizfrei.
3. **Alte Übung:** alle Slots weiter nur mit alten Reizen.

Wachstum an ist der erste Versuchsarm; nach beobachteter
Ereignisgrenze wurde ein getrennter Diagnose-Durchlauf ohne
Wachstum ergänzt. Die Ereignisgrenze blieb unverändert. Zwei
Trainingszweige desselben Seeds wurden mit Wachstum abgebrochen;
fehlende Proben werden nicht als falsch oder richtig gezählt.
Mit Wachstum aus gab es keinen Abbruch. Interne Exploration
bleibt im Training wie zuvor konfiguriert. Externe Angebote je
Reiz treten in Zweierblöcken ausgeglichen auf. In den
Prüfkopien sind Feedback, beide Arten von Exploration, Wachstum
und Gewichtsschreibungen aus. Native und Membran-0-Proben werden
getrennt berichtet. Für jedes einzelne erwartete Signal gilt:
richtiger Motor erst nach dem zweiten Reiz, kein früher oder
zusätzlicher Motor.

## Native Proben: beide alten bzw. beide neuen Antworten im selben Netz

| Wachstum | Arm | Beide alten zu Slot 32 | Beide alten zu Slot 128 | Beide neuen zu Slot 128 | Alle vier zu Slot 128 | Fehlend |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| an | Gemischt | 14 | 4 | 9 | 2 | 0 |
| an | Pausenkontrolle | 14 | 10 | 0 | 0 | 1 |
| an | Alte Übung | 14 | 9 | 0 | 0 | 1 |
| aus | Gemischt | 9 | 4 | 3 | 0 | 0 |
| aus | Pausenkontrolle | 9 | 7 | 0 | 0 | 0 |
| aus | Alte Übung | 9 | 7 | 0 | 0 | 0 |

Vor der Einführung schafft kein Netz beide neuen Antworten.
Keiner der an Slot 32 erfolgreichen alten Doppelrepertoires
bleibt im gemischten Arm an allen sieben Folgeprüfpunkten
korrekt. Mit Wachstum stimmen die alten Antworten bei nur einem
Netz durchgehend für **einen einzelnen** Reiz (9255213, P→Q,
native Probe). Dessen gesamte Spur nichtnullgewichtiger Eingänge
nimmt fünf unterschiedliche Formen an; die beobachteten
Eingänge am Zielmotor wechseln dabei nicht. In keiner Variante
bleibt dasselbe Viererrepertoire an allen Folgeprüfpunkten
korrekt. Das ist eine Stichprobe an zwölf festgelegten
Zeitpunkten, kein Nachweis über sämtliche Episoden dazwischen.

Auch mit Membran 0 zeigt der gemischte Arm Einbußen beim alten
Doppelrepertoire (mit Wachstum 14→3, ohne 15→4), bei
gleichzeitigen Erfolgen auf neuen Reizen (9 bzw. 2 vollständige
neue Paare am Ende). Die Pass-/Fehlerzahlen schwanken schon in den
beiden Kontrollen; Interferenz mit neuem Lernen ist daher von
allgemeiner Instabilität zu unterscheiden. Die sich ändernde
Impulsspur liefert einen Kandidaten für eine Pfadprüfung, keinen
Nachweis, dass sich eine Abhängigkeit verlagert hat.

## Reproduktion

CMake-Ziel `eve_research_c2_longitudinal_outputs`. Beide Varianten
lieferten jeweils zweimal byte-identische CSVs. 839 Kernprüfungen
und 12 Strukturprüfungen bestanden.

```sh
./eve_research_c2_longitudinal_outputs /path/to/scratch/growth-on
./eve_research_c2_longitudinal_outputs /path/to/scratch/growth-off --growth-off
python3 scripts/check-c2-longitudinal-outputs.py growth-on
python3 scripts/check-c2-longitudinal-outputs.py growth-off
```
