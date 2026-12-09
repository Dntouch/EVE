# C.2: Schwellenhistorie der 16 neuen Seeds

050 zeigte, dass keiner der 16 festgelegten Seeds das für W1 nötige
Auswahlkriterium am Ende der 16. Erfahrung erfüllte. Hat eine der
registrierten neuen Kanten zuvor einen geeigneten Zwischenstand
erreicht und später wieder verloren? Die Gegenprüfung wertet die
bestehenden Originalzeilen aus; sie ändert keine Simulationsregel.

Die Registrierung geschieht nach einer Episode. Der C.1-Lauf
aktualisiert `first_weight_one_episode` und `first_threshold_episode`
durch Abfragen des jeweiligen **Episodenendzustands**. Die
Schwelle ist hier fest 2, das beobachtete Fenster umfasst die
ersten 16 Episoden. Der Name „first“ bezeichnet den ersten
beobachteten Endzustand, nicht jeden einzelnen Gewichtsschreibvorgang.

- 215 gewachsene Kanten aus 16 Seeds, ohne fehlende Seedzeilen.
- Acht waren an mindestens einem beobachteten Episodenende auf
  Gewicht 1 oder höher. Am letzten Ende blieben vier bei 1,
  vier standen wieder bei 0.
- Null erreichten an einem beobachteten Episodenende Gewicht 2.
  Damit gibt es hier keinen belegten Verlust einer zuvor
  beobachteten 2. Ein kurzzeitiges 2 innerhalb einer Episode
  kann diese Tabelle aber nicht ausschließen.

EVEs Einwand ist zutreffend: Das sind beschreibende Befunde dieser
16 Seeds, kein Nachweis dafür, warum eine Kante ihr Gewicht
nicht hält, und kein Urteil über Lernen oder andere Seeds.
Die lokale Gegenprobe 051 ist davon getrennt: Sie manipulierte
Maske und Explorationsfreigabe tatsächlich; 052 enthält keinen
solchen Eingriff. Regressionstests bewerten nicht die Hypothese.

Die nächste schärfere Prüfung derselben Frage müsste für genau
diese Seeds die tatsächlich angewandten Gewichtsschreibvorgänge
während der 16 Episoden auswerten, nicht eine neue Stichprobe suchen.

```sh
d=research/results/c2/fresh-cohort
python3 scripts/check-c2-fresh-threshold-history.py "$d" | diff -u "$d/threshold-history.csv" -
```
