# RELEASE — Kekulé 0.4.2

Nachprüfung des uncommitteten Arbeitsstands von `kekule-0.4.0` auf `9171a13`. Die Implementierungs- und Testdateien entsprechen dem Prüf-Tree `322de98d9ac0af7bf701414f9b4ae4a91ecf501e`.

Die vier ursprünglichen Reproduktionen sind behoben. Zwei neue P3-Befunde betreffen einen Host mit grob gerundeter Songposition bei bestimmter Blockaufteilung und das Abbrechen einer Mausrad- oder Reset-Geste während des Begin-Callbacks. Beide sind im fensterlosen Prüfer belegt. Für die Freigabe gewichte ich die dafür nötigen Host-Bedingungen als Randfälle.

## Status von TC-R25 bis TC-R28

| Befund | Ergebnis und Beleg |
| --- | --- |
| TC-R25 | **Behoben.** Der Wiederanschlag von G4/900 bleibt auch nach Freigabe eines der 256 Tabellenplätze im Überlauf. Ein Release reicht für beide Gates. Der Test prüft außerdem zwei IDs derselben Tonhöhe in beiden Release-Reihenfolgen, nummernlose Noten daneben und `Restart()`. Für jede noch gespeicherte ID prüft `EndNote` die exakten Treffer vor dem nummernlosen Fallback. Bei mehreren Überlauf-IDs desselben Kanals und Tons zählt die zuletzt angeschlagene. Lässt man diese zuerst los, kann das Gate für ältere Überlaufnoten derselben Taste bereits schließen. `source/processor.cpp:336`, `source/processor.cpp:358`, `tests/test_plugin.cpp:2429`. |
| TC-R26 | **Behoben für die geprüften Loops.** Der 24-Sample-Loop ab Sample 2966 bei 48 kHz/120 BPM liefert bei jedem Durchlauf denselben S&H-Wert. Ein-Sample-Durchläufe blieben an den Modulationsticks ebenfalls stabil. Flush-Aufrufe mit abweichender Position, Tempo und Spielstatus änderten das Ergebnis nicht. Beim 24-Sample-Loop mit wechselnden 60 und 180 BPM war die Songposition pro Tempo reproduzierbar. Ein laufender Song mit konstant null gemeldetem Sample-Zähler, exakter PPQ und Ein-Sample-Blöcken lief im Prüfer stetig. Ein stehender Sample-Zähler zusammen mit gerundeter, wiederholter PPQ kann weiterhin wie ein Loop aussehen. `source/processor.cpp:430`, `source/processor.cpp:619`, `tests/test_plugin.cpp:2511`. |
| TC-R27 | **Ursprünglicher Fall behoben, weitere Blockabhängigkeit siehe TC-R29.** Für Rundung auf 1/96 und 1/24 Viertelnoten waren Blöcke von 12, 64, 333 und 2048 Samples in den Produkttests samplegenau gleich der exakten Referenz. Bei einem gemeldeten Wechsel von 120 auf 140 BPM wird eine PPQ-Abweichung von 0,004 Vierteln beim nächsten Block übernommen. Bei echten ±0,2 BPM Abweichung und konstant gemeldetem Tempo verfolgt die Modulation den Song in Schritten. Die Mindestzahl von 64 Blöcken verlängert die Wartezeit bei größeren Blöcken. `source/processor.cpp:403`, `source/processor.cpp:472`, `tests/test_plugin.cpp:2539`. |
| TC-R28 | **Für Ziehgesten behoben, weitere Eingabewege siehe TC-R30.** Der fensterlose Widget-Test erhält genau ein Begin und ein End, wenn `LetGo()` aus Begin, Änderung oder End wieder in den Ring führt. Beim Abbruch aus Begin folgt kein Wert. `Editor::close` ruft für die Ringe ebenfalls `LetGo()` auf. `source/widgets.cpp:370`, `source/widgets.cpp:481`, `source/editor.cpp:541`, `source/editor.cpp:821`. |

## Neue Befunde

### TC-R29 · P3 · Gleich getaktete Host-Blöcke können PPQ-Rundung zur scheinbaren Drift machen

**Nachgewiesen, fensterloser Host-Test.** Bei 48 kHz und konstanten 117,1875 BPM entspricht der PPQ-Rasterabstand von 1/24 Vierteln exakt 1024 Samples. Der Sample-Zähler läuft korrekt weiter. Der Host startet auf Rasterposition 0, gibt einen ersten Block mit 512 Samples ab und rundet anschließend am Beginn jedes 1024-Sample-Blocks die PPQ ab. Jeder Blockstart fällt so in dieselbe Hälfte des PPQ-Rasters. Der Fehler liegt konstant bei −1/48 Vierteln und erfüllt die Driftprüfung über 1 ms, 1 s und 64 Blöcke, obwohl das Tempo exakt ist.

Nach insgesamt 82.432 Samples stand die Modulation mit 1024er-Blöcken rund 0,02067 Viertel hinter dem Song. Die Referenz mit exakter PPQ und der gerundete Lauf mit 256er-Blöcken ergaben dieselben Stereo-Samples. Gegen diese Referenz betrug die maximale Sampledifferenz des gerundeten 1024er-Laufs 0,03015. Bei 120 BPM und echten ±0,2 BPM Tempoabweichung setzte der kleine Block die Drift früher zurück. Nach 143.360 Samples lagen 64er-Blöcke rund 0,0046 bis 0,0048 Viertel und 2048er-Blöcke rund 0,0098 bis 0,0101 Viertel daneben.

**Kleinste Korrektur:** Bei nachweisbar gerasterten PPQ-Meldungen die durch Rundung erklärbare Abweichung aus der Driftwertung herausnehmen. Im Prüffall muss ein konstanter Versatz innerhalb eines Rasterintervalls ohne Positionssprung bleiben. Den bestehenden Test für anhaltende echte Tempoabweichung daneben beibehalten.

Fundstellen `source/processor.cpp:403–420`, `source/processor.cpp:472–489`, `source/processor.h:85–93`.

### TC-R30 · P3 · Mausrad und Strg-Klick senden nach Abbruch im Begin-Callback noch einen Wert

**Nachgewiesen, fensterloser Widget-Test.** Im Begin-Callback einmal `LetGo()` aufrufen, wie es auch der Editor beim Schließen oder Seitenwechsel für die Ringe macht. Für eine Ziehgeste kommen Begin und End. Beim Mausradschritt sowie beim Strg-Klick auf einen Ring mit Tiefe 0,5 kommen Begin, Wertänderung und End. Beide Pfade führen die Wertänderung nach dem Abbruch weiter aus. Der Widget-Test hält den Ring am Leben und prüft die Callback-Reihenfolge.

**Kleinste Korrektur:** Für Mausrad und Reset denselben Abbruchpfad wie beim Ziehen verwenden. Vor Begin die Geste registrieren. Nach dem Callback nur bei weiterhin aktiver Geste einen Wert senden, und End über denselben Abschluss auslösen, den `LetGo()` benutzt.

Fundstellen `source/widgets.cpp:370–382`, `source/widgets.cpp:465–471`, `source/widgets.cpp:481–497`, `source/widgets.cpp:515–523`, `source/editor.cpp:541–550`, `source/editor.cpp:821–835`.

## Build und Regressionen

- Eigener Release-x64-Build mit Visual Studio 2026, MSVC 19.51 und dem SDK des Haupt-Checkouts. Der Steinberg-Validator meldete **47 bestanden, 0 fehlgeschlagen**. Die drei Compilerwarnungen kamen aus VSTGUI.
- CTest **4 von 4** für `engine`, `modulation`, `adapter` und `provenance`. Der separate Plugin-Lauf endete mit **PASS**. Er verwendete eine temporäre Kopie des Produkttests, in der nur der Aufruf des nativen Fenstertests durch die zusätzlichen Prüffälle ersetzt war.
- Der trockene Firmware-Vergleich, der samplegenaue Test mit stummen Modulationsrouten, die 53 Parameter im Controller und die State-Tests bestanden. Der Diff enthält keine Änderungen an Engine, Adapter, Controller, Parameterdefinitionen oder State-Format. Die Änderungen an der Notenverwaltung betreffen das Modulations-Gate.
- Eigener Lauf ausschließlich in Release und ohne natives Editorfenster, DAW oder Hörtest.
