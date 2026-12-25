# Umsetzung der Nachprüfung von Kekulé 0.4.1

25. Dezember 2026 · Claude · Version 0.4.2, uncommitteter Arbeitsstand von
`kekule-0.4.0` auf `9171a13`

Alle vier Befunde aus [CODEX_REVIEW_0.4.1.md](CODEX_REVIEW_0.4.1.md) sind
nachvollzogen und behoben. Geändert sind nur `source/processor.*` und
`source/widgets.cpp`; Parameter und State-Format bleiben gleich.

| Befund | Umsetzung |
| --- | --- |
| TC-R25 | Nummerierte Noten jenseits der 256 Plätze stehen in einer eigenen Tabelle je Kanal und Tonhöhe, mit der Nummer der zuletzt angeschlagenen. Eine Note steht nie in beiden Tabellen: Ein Wiederanschlag lässt sie, wo sie ist. Tasten ohne Nummer sind davon getrennt |
| TC-R26 | Steht die Sample-Zählung wieder am Anfang des letzten Blocks, entscheidet die musikalische Position. Steht auch sie dort, war der Block ein ganzer Loop-Durchlauf. Ist sie weitergelaufen, führt der Host keine Sample-Zählung |
| TC-R27 | Läuft die Sample-Zählung stetig und bleibt das Tempo gleich, gilt eine Abweichung bis 0,05 Viertel als Rundung des Hosts und ändert nichts. Bleibt sie mindestens 1 s und 64 Blöcke lang auf derselben Seite über 1 ms, gilt sie als Drift und wird um ihren kleinsten Wert ausgeglichen. Bei Tempowechsel, Sprung, fehlendem Tempo oder größerer Abweichung gilt die Position wie bisher sofort |
| TC-R28 | `ModRing::EndDrag` löscht beide Flags vor dem Callback. Endet die Geste schon im Begin-Callback, folgt kein Wert mehr |

## Anmerkungen

- **TC-R25:** Mehr als 256 zugleich gehaltene Noten kommen im normalen Spiel
  nicht vor; praktisch ist das kein P2. Mehrere Überlauf-Noten derselben
  Tonhöhe zählen weiterhin als eine. Das Gate schließt jetzt mit dem Release
  der zuletzt angeschlagenen und nicht mehr mit dem ersten; der Testfall aus
  0.4.1 ist entsprechend geändert.
- **TC-R26:** Der Vergleich kommt ohne Cycle-Daten aus, also ohne eine
  weitere Anforderung an den Host. Grenze: Ein Host ohne Sample-Zählung, der
  zugleich die Position grob rundet, wird weiter blockabhängig nachgeführt.
- **TC-R27:** Weicht das genannte Tempo dauerhaft leicht vom Song ab, folgt
  die Modulation in Schritten statt laufend. Im Test (0,2 BPM daneben, 20 s)
  bleibt der Abstand unter 0,01 Viertel.

## Prüfung

- Release und Debug gebaut (VS 2026, MSVC), keine Warnung im eigenen Code;
  Steinberg-Validator je 47 bestanden, 0 fehlgeschlagen;
  `ctest -R "^torus-classic\."` je 5 von 5.
- Neu: `TestModulationReview2` in `tests/test_plugin.cpp`, ohne Fenster. Mit
  1/96 und 1/24 Viertel Rundung und Blöcken zu 12, 64, 333 und 2048 Samples
  ist der Klang Sample für Sample der eines exakten Hosts.
- Gegenprobe in einer Kopie: acht Rücknahmen einzelner Korrekturen, jede
  scheiterte an der zugehörigen Prüfung; die unveränderte Kopie bestand.
- Die VSTGUI-Initialisierung steht im Testprogramm jetzt in `main`, weil der
  Ring-Test sie braucht. Ein Fehlschlag beendet das Programm sofort.

Nicht geprüft: Fenster, DAW, Hören und ein Host, der die Position wirklich
grob rundet.
