# C.2 072: Replikationsplan vor dem Lauf

Primärer Vergleich: nach 16 Episoden, beide Prüf-Reize Q/R,
Membran 0, Wachstum und autonome interne Exploration im Training
aus, Archivplan gegen ausgeglichene externe Zuteilung. In der Probe
auch kein externer Hilfsimpuls, Feedback, Wachstum oder Schreiben.
64 neue Seeds, je 16 in vier gleich großen Gruppen
(Aufgabe P_to_Q_or_R/mixed_A_B × Zuordnung normal/invers);
beide Pläne starten je Seed aus demselben Anfangsnetz. Die feste
Seed-Liste liegt in `research/results/c2/balanced-explorer-holdout-manifest.csv`.
Seeds, Laufdauer und Prüfregeln bleiben nach Ergebniszugriff unverändert.

Primärer Effekt: mittlere gepaarte Differenz der korrekten Q/R-Proben
pro Seed (0, 1/2 oder 1 Trefferquote je Plan). 95-Prozent-Perzentilintervall
aus 20.000 Bootstrap-Ziehungen mit festem Analyse-Seed 7216,
Wiederziehung ganzer Seeds getrennt innerhalb der vier Gruppen.
Beide Reize desselben Seeds bleiben gekoppelt.

Breit repliziert in dieser Kohorte nur, wenn **alle** Kriterien
erfüllt sind: mindestens +10 Prozentpunkte, untere Intervallgrenze
strikt über 0 und Nettogewinn strikt positiv in **jeder** der acht
vorab festgelegten Zellen (Q/R × Aufgabe × Zuordnung). Alle
Gains/Losses und alle Zellen berichten, auch wenn Kriterien fehlen.
Null-Differenzen zählen nicht als Beleg. Restmembran erhalten und
Messpunkte 0/8 sind sekundär, ohne nachträgliche Umdeutung.
Keine Aussage über neue Aufgaben, Lernregeln oder Wachstum.
