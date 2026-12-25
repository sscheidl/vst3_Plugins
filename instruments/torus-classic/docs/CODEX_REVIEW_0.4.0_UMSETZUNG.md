# Umsetzung der Prüfung von Kekulé 0.4.0

25. Dezember 2026 · Claude · Version 0.4.1, uncommitteter Arbeitsstand von
`kekule-0.4.0` auf `9171a13`

Alle zehn Befunde aus [CODEX_REVIEW_0.4.0.md](CODEX_REVIEW_0.4.0.md) sind
nachvollzogen und behoben. Parameter und State-Format sind unverändert.

| Befund | Umsetzung |
| --- | --- |
| TC-R15 | `Processor::Processor` fordert Tempo, Songposition und Transportstatus an. Der Test-Host liefert nur noch, was angefordert ist |
| TC-R16 | `Modulation::NoteOn` merkt sich den Anschlag; `TickEnvelope` wertet ihn genau einen Tick als Attack aus, auch bei geschlossenem Gate. Ein beim Blockanfang schon losgelassener Bildschirmanschlag hält das Gate nicht mehr |
| TC-R17 | Nummerierte Noten (`noteId` außer −1) stehen einzeln in einer festen Tabelle mit 256 Plätzen, darüber hinaus gilt Kanal und Tonhöhe. Ein Note-off mit Nummer beendet diese Note oder eine ohne Nummer angeschlagene, eines ohne Nummer die älteste ihres Kanals und ihrer Tonhöhe |
| TC-R18 | `previous` gilt nur noch für Anschläge, wie in 0.3.1. Die Reihenfolge der Gate-Änderungen hält der Adapter |
| TC-R19 | Mit SYNC ist der Rad- und Tastenschritt der drei Rate-Regler 1/17, also eine Division. Die Division wird im Double bestimmt und reist im Ereignis mit |
| TC-R20 | Ein Sprung wird an `projectTimeSamples` erkannt (mehr als ein Sample daneben) und immer übernommen. Ohne brauchbare Zählung gilt 1 ms statt 0,01 Viertel |
| TC-R21 | Im synchronen Lauf führt S&H Schritt und Restphase des freien Laufs mit. README: Die Wiederholbarkeit gilt den Zielwerten; Smooth gleitet vom Vorzustand aus |
| TC-R22 | `Editor::EndGestures` für beide Wege des Seitenwechsels und für `close()`. `ModRing::LetGo` macht eine offene Quellenliste ungültig |
| TC-R23 | Jede Änderung von Quelle oder Tiefe eines Reglers löscht den zuletzt gemeldeten Anzeigewert, auch wenn Aus und Ein im selben Quantum liegen |
| TC-R24 | `AcceptedValue` macht aus MIX an einem MIX-Eingang „keine Quelle“: im Controller, im Prozessor und beim Laden |

Dazu die beiden Textstellen (LFO-Höchstrate in der README, Ausgabezeile von
`TestState`).

## Anmerkungen

- **TC-R16:** Ein Bildschirm-Klick, der ganz in einen Host-Block fällt, gibt
  der Hüllkurve jetzt nur einen Schritt Attack (0,25 ms). Bei großen Puffern
  und sehr kurzen Klicks ist die Hüllkurve damit kaum zu hören. Dafür hängt
  das Ergebnis nicht mehr vom Block ab, wie vorgeschlagen.
- **TC-R20:** Bei einem Host ohne Sample-Zählung bleibt ein Sprung unter 1 ms
  liegen.
- **TC-R24:** Die Parameterliste des Hosts zeigt MIX weiterhin an, weil die
  Quellennummern gleich bleiben. Die Auswahl fällt auf „None“ zurück.

## Prüfung

- Release und Debug gebaut (VS 2026, MSVC); Steinberg-Validator je 47
  bestanden, 0 fehlgeschlagen; `ctest -R "^torus-classic\."` je 5 von 5.
- Neue Tests: `TestModulationReview` in `tests/test_plugin.cpp`, Ergänzungen
  im vorhandenen Fenstertest und in `tests/test_modulation.cpp`.
- Gegenprobe: In einer Kopie ließ sich jede Korrektur einzeln zurücknehmen.
  Alle 13 Varianten scheiterten an der zugehörigen Prüfung, die unveränderte
  Kopie bestand (Abschrift in `logs/counter-check.log` beim bereitgestellten Stand).
- Nicht geprüft: die offene Quellenliste beim Seitenwechsel (nur am Code),
  ein direkter Vergleich mit den Samples von 0.3.1 oder 0.4.0 (den trockenen
  Pfad deckt wie bisher der Firmware-Vergleich ab), Fenster, DAW, Gehör.
- Last (48 kHz, `bench_torus_classic 8 mod`): die Quellen 0,06 % eines Kerns,
  alle fünf Regler moduliert bis 0,16 Prozentpunkte mehr als ohne Modulation.
