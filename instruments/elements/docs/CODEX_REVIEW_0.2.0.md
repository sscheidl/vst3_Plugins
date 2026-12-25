# Mendelejew 0.2.0 – Codeprüfung

25. Dezember 2026 · Codex · `7618fc5..19b5933` auf `elements-0.1.5`

Mono-Kompatibilität, State-Migration und der Weg des POLY-Parameters sind bestätigt. Bei überlappenden Noten gleicher Tonhöhe kann ein Note-off die falsche Note beenden. Weitere Befunde betreffen sehr schnelle Wechsel der Stimmenzahl und die Fehlerbehandlung.

## Befunde

### EL-R09 · P2 · Ein Note-off kann eine andere gültige VST3-Note beenden

`Processor::ReadEvents()` reduziert jede Note auf ihre Tonhöhe. Der polyphone Allocator interpretiert zwei Note-ons gleicher Tonhöhe als dieselbe Taste und verwendet dieselbe Stimme. Das spätere Note-off für die erste Note schließt auch das Gate der zweiten. Das betrifft gültige VST3-Events mit eigener `noteId`, auch auf demselben Kanal. Die Reduktion auf die Tonhöhe gab es bereits bei Mono. Durch die neue Stimmenzuweisung betrifft sie auch die Trennung unabhängiger polyphoner Noten.

Reproduktion im POLY-2-Modus mit gestrichenem, trockenem Klang. C4 mit `noteId=11`, dann C4 mit `noteId=12`, dann ausschließlich Note-off für ID 11. Im lokalen Host-Test fiel der RMS-Pegel gegen Ende der Messung von 0,082 im Kontrolllauf ohne Note-off auf `6,45e-7` mit Note-off für ID 11. Die Trennung sollte auf der VST3-Notenidentität beruhen und bei fehlender ID den MIDI-Kanal berücksichtigen.

Fundstellen `source/processor.cpp:268` (`ReadEvents`), `engine/engine.cpp:154` (`ChooseVoice`), `engine/engine.cpp:420` (`NoteOff`).

### EL-R10 · P3 · Schnelles Ab- und Aufschalten kann eine eigentlich erhaltene Stimme stehlen

Eine nach dem Hochsetzen wieder verfügbare Stimme bleibt bis zum Ende ihrer laufenden 4-ms-Ausblendung von `ChooseVoice()` ausgeschlossen. Ein neues Note-on kann daher eine erhaltene Stimme stehlen, obwohl die aktuelle Stimmenzahl Platz für beide Tasten bietet. Sobald die Ausblendung endet, wird die freigewordene Stimme nicht mit einer der weiterhin gehaltenen Tasten belegt.

Separater Engine-Test bei 48 kHz. In POLY 2 die Tasten 60 und 64 halten, auf Mono schalten, ein Quantum rendern und zurück auf POLY 2 schalten. Taste 67 drücken. Nach der Ausblendung ist nur eine Stimme aktiv. Nach Note-off 67 ist keine Taste mehr in der Engine gehalten, während 60 physisch weiter gedrückt ist. Ein erneuter Anschlag auf 60 funktioniert. Die reguläre Bedienung per Maus liegt außerhalb dieses kurzen Zeitfensters.

Fundstellen `engine/engine.cpp:154`, `engine/engine.cpp:316`, `engine/engine.cpp:554`.

### EL-R11 · P3 · Nach dem Guard kann der nächste Anschlag auf einer gesunden Stimme ausfallen

Der Guard setzt `last_gate` für alle Stimmen auf false. Die gesunden DSP-Stimmen wurden im Fehlerquantum gegebenenfalls noch mit offenem Gate gerendert. Kommt im nächsten Quantum ein Note-on für dieselbe Stimme an, überspringt `Strike()` das Schließquantum. Der DSP sieht weiterhin ein offenes Gate und erkennt keine steigende Flanke. Der Fehlerzähler und die interne Tastenliste können dabei den erwarteten Zustand zeigen.

Beim injizierten Fehler auf Stimme 0 und direktem Wiederanschlag der gesunden Stimme 1 lag der Spitzenwert der folgenden 50 ms bei rund `8,1e-11`. Ein zusätzliches Quantum mit geschlossenem Gate vor dem Anschlag ergab `0,426`. Nur bei neu initialisierten DSP-Stimmen sollte die Engine ein bereits geschlossenes DSP-Gate annehmen.

Fundstellen `engine/engine.cpp:173`, `engine/engine.cpp:539`, `core/elements/dsp/voice.h:78`.

### EL-R12 · P3 · Ein Guard-Reset von Stimme 0 gibt den gesunden Stimmen kurz den Default-Patch

Die Patch-Referenz in `Render()` zeigt auf Stimme 0. Bei einem Fehler in deren Ausgabe initialisiert `StartDsp(0)` den referenzierten Patch noch in derselben Schleife neu. Spätere Stimmen kopieren in diesem Quantum die DSP-Defaults. Damit kann der Guard auf den gesunden Stimmen kurz die aktuellen Reglerwerte und den Freeze-Zustand überschreiben. Ein Patch-Snapshot vor der Schleife würde den Klangzustand für das ganze Quantum festhalten.

Fundstellen `engine/engine.cpp:464`, `engine/engine.cpp:514`, `engine/engine.cpp:531`, `core/elements/dsp/part.cc:58`.

## Weitere Prüfpunkte

- **Mono und Stimmenzuweisung.** Stimme 0 behält die bisherige Gate- und Letzte-Taste-Logik, denselben Seed und die Reihenfolge der Ausgangsberechnungen. Der Mono-Pfad übernimmt die Samples der Stimme vor der Summe direkt. Die getrennten Builds lieferten für die geprüften monophonen SPACE-Verläufe bei 32, 48 und 96 kHz identische Hashes. Der Engine-Test vergleicht außerdem eine Note bei 1 und 16 Stimmen Sample für Sample. Bei konstanter Stimmenzahl ignorieren Note-offs für gestohlene Tonhöhen einen anderen aktiven Ton. Gleichheit der Tonhöhe trotz unterschiedlicher Notenidentität ist EL-R09. `AllNotesOff()` leert die Tastenliste und die wartenden Gates. Beim normalen Wechsel zu Mono behält Stimme 0 ihre Taste.
- **Ruhende Stimmen und Echtzeit.** Das Zurücksetzen nach mindestens 2000 leisen Quanten ist durch offenes Gate sowie anhängige Schließ- oder Anschlagquanten gesperrt. Eine gehaltene, stumme Stimme bleibt erhalten. `Part::Init` und das erneute Seeden reproduzieren im Test eine frische Stimme. Speicher für alle Parts, Hallpuffer und Event-Queues steht nach `Prepare()` bereit. Schleifen und Initialisierungen im Engine-Pfad haben feste Grenzen. Der Kaltstart kann gleichzeitig bis zu 15 zusätzliche Leerlaufquanten berechnen. Die Lastmessung über gehaltene Stimmen misst die Dauerlast. Der Allocation-Test erfasst auch Steals, Ab- und Aufschalten, Ruhestand und Guard.
- **Pegel und Freeze.** Der gewählte Summenpfad begrenzt den Ausgang gemeinsam. Laute Akkorde können die Ausgangsgrenze erreichen, wie im Auftrag beschrieben. Aktive eingefrorene Hallfahnen halten ihre Stimmen im Renderpfad. Eine eingefrorene Stimme ohne Signal kann weiterhin zur Ruhe kommen. Beim Reduzieren der Stimmenzahl endet der Hall ausgeschiedener Stimmen mit deren Ausblendung. Die musikalische Bewertung des Summenpegels und der Last im DAW-Projekt bleibt bei der Hör- und Hostprüfung.
- **State.** Controller und Prozessor verwenden `kSavedIndex` zum Zuordnen der Werte. V3 hängt ID 120 hinter die bisherigen 19 Werte. V1 und V2 laden eine Stimme. Die Damping-Migration aus V1 gilt weiterhin. Ein abgeschnittener Stand wird vor der Übernahme abgelehnt. Nachfolgende Bytes bleiben wie bisher ungelesen. Pitch Bend steht weiterhin außerhalb der gespeicherten Werte.
- **Event- und Editorpfad.** Index 19 liegt statisch abgesichert unter der Adaptergrenze. Mehrere Änderungen derselben Art im selben Quantum werden auf den letzten Wert reduziert, bei voller Queue darf der jüngste wartende Punkt durch einen späteren ersetzt werden. Die sichtbare Stimmenzahl ist vor den Note-Events des betreffenden Quantums wirksam. ID 120 ist eine Liste mit vier Schritten und ohne MIDI-Zuordnung oder `kCanAutomate`. Der Editor führt die VST3-Editiergeste aus und aktualisiert seine Beschriftung über den Controller. Beim Öffnen liest er den aktuellen Parameterwert. Beim Schließen verwirft er den View-Zeiger und setzt `shown_polyphony_` zurück.

## Verifikation

Eigenes Release-Build mit Visual Studio 2026 Build Tools, MSVC 19.51 und dem eingebundenen SDK `9fad977`. Das Worktree stand bei `07959fe`, dessen Diff zu `19b5933` die Briefings betrifft. Build und Tests liegen unter `.work/elements-0.1.5/review-codex-ms-020`. Der Steinberg-Validator bestand 47 von 47 Prüfungen. CTest bestand alle vier Tests (`elements.dsp`, `elements.engine`, `elements.plugin`, `elements.provenance`). Die Lastmessung der Engine bei 48 kHz ergab im parallelen Testlauf 4,1 %, 35,0 % und 60,9 % eines Kerns für 1, 8 und 16 klingende Stimmen. Das Zurücksetzen aller 16 Parts lag in diesem Lauf bei 142 µs. Der separate Bericht zu 0.1.5 behandelt den Resize-Griff und SPACE.
