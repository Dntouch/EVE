# 0039 – Lokaler Handlungsbeitrag bleibt Diagnostik

**Status:** angenommen
**Datum:** 8. Dezember 2026
**Ursprung:** Forschungsphase C.2

## Entscheidung

Die lokale kontrafaktische Beitragsdiagnose und ihre Kausalinfrastruktur
werden übernommen. Sie wird nicht als Produktions-Lernregel verwendet. Es
wird kein automatischer Gewichtsschutz, Schreib-Gate oder Rollback aktiviert.

## Begründung

24 Kandidaten wurden prospektiv ohne Aufgaben- oder Zielwissen ausgewählt. In
13 Fällen veränderte ihre Vor-Handlungsablation das Verhalten. Das neue lokale
Margensignal und zeitliche Eligibility sagten in der ausgewählten Population
jedoch beide alle 24 Kandidaten positiv voraus. Der zusätzliche lokale Wert
trennt damit beitragende und nicht verhaltenskausale Fälle noch nicht.

Zudem unterscheiden sich unmittelbarer Empfängerwechsel, ausgeführte
Handlung, konkrete Gewichtsschreibung und späteres A/B-Repertoire. Eine
Produktionsregel auf Basis nur einer dieser Ebenen würde die bereits in C.1
belegte verteilte Unterstützung erneut auf ein Einzelgewicht reduzieren.

## Folgen

- C.2-Diagnosen bleiben beobachtend und nicht persistent.
- Künftige Selektoren müssen auch Fälle ohne lokal vorhergesagte
  Notwendigkeit und echte Mehrfachkonkurrenz prospektiv einschließen.
- Ein technischer Langzeitabbruch bleibt offen dokumentiert.
- Growth, autonome interne Exploration und S4 bleiben standardmäßig aus.
- Eine nächste Forschungsstufe benötigt eine neue Entscheidungsvorlage.
