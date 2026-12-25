# Mendelejew 0.2.3 – dritte Nachprüfung

25. Dezember 2026 · Codex · `elements-0.1.5` · Produktstand `72b55fc` gegenüber `0f735ee`

**Ergebnis: RELEASE im geprüften Umfang.** EL-R17 und EL-R18 sind behoben. Die gezielten Nachprüfungen ergaben keine neuen funktionalen Befunde.

## EL-R17 · Reihenfolge nach dem Mono-Rückfall

Der Mono-Rückfall übernimmt jetzt mit Tonhöhe, Velocity und Schlüssel auch den ursprünglichen Anschlagzeitpunkt. Für die Reproduktion habe ich in POLY 2 C4/11 und C4/12 angeschlagen, auf MONO gewechselt, G4/13 angeschlagen und losgelassen, zurück auf POLY 2 gewechselt und zwei Note-offs ohne ID für C4 gesendet.

Der erste Release löste in Engine und Prozessor die klingende C4/11. Der zweite verbrauchte den Eintrag der stummen C4/12. Nach beiden Releases wurden jeweils **0 gehaltene Tasten** gemeldet. Im Prozessor lag der Pegel zwischen den Releases bei **−53,67 dB** und entsprach dem Mono-Kontrolllauf. In 0.2.2 blieb beim Wechsel zurück auf POLY 2 nach dem ersten Release eine Taste gehalten, mit −17,38 dB im gleichen Messfenster.

Fundstellen `engine/engine.cpp:624`, `tests/test_engine.cpp:1123`, `tests/test_plugin.cpp:663`.

### Zeitstempel im Altersvergleich

`Strike()` setzt Schlüssel und Zeitpunkt zusammen. Der Mono-Stapel speichert diesen Zeitpunkt und gibt ihn beim Rückfall zurück. Der Wechsel zu MONO übernimmt den Schlüssel von Stimme 0 samt Zeitstempel in den Stapel. Beim Wechsel zu POLY behält Stimme 0 diese Daten und die übrigen gehaltenen Einträge werden mit ihren eigenen Zeitstempeln in die Liste der verdrängten Tasten übernommen. Auch Voice Steal, Herunterschalten und Überlauf des Mono-Stapels übernehmen die jeweilige Anschlagzeit.

Polyphone Releases aktualisieren den Zeitstempel einer Stimme für die Zuteilung erst zusammen mit dem Schließen ihres logischen Gates. Der Release-Vergleich berücksichtigt diese Stimme anschließend nicht mehr. Bei einer wartenden Taste gilt der Zeitpunkt des Note-on, auch wenn der DSP-Anschlag bis zum Ende des Fades aussteht. In diesen Pfaden fand ich keinen weiteren Fall, in dem der Altersvergleich den Zeitstempel einer anderen Taste oder eines Releases heranzieht.

Fundstellen `engine/engine.cpp:123`, `engine/engine.cpp:278`, `engine/engine.cpp:426`, `engine/engine.cpp:549`, `engine/engine.cpp:567`, `engine/engine.cpp:585`.

## EL-R18 · Tonhöhe und Velocity beim Fade-Beginn

Der Produkttest reproduziert den direkten Engine-Ablauf mit 60 und 64, Wiederanschlag von 60, zwei Quanten, Anschlag 91 mit Velocity 10 und anschließendem MONO vor dem nächsten Render. Die Fade-Ausgabe entsprach Sample für Sample der Kontrolle ohne 91. Im eigenen Prüfer sank die größte Stereo-Sampledifferenz von 0,04625 mit 0.2.2 auf **0** mit 0.2.3.

Bei einer bereits gerenderten Stimme bleiben `dsp_note` und `dsp_velocity` am Fade-Beginn auf den zuletzt an den Part übergebenen Werten. Änderungen an den gemeinsamen Stimmreglern wirken weiterhin. Eine ungerenderte oder frisch initialisierte Stimme erhält die Note ihrer Taste für das Idle-Quantum, bleibt im Fade bei geschlossenem Gate und hat keinen alten Klang, den die Zuteilung umstimmen könnte. Der eigene Prüfer bestätigte in beiden Fällen bei drei geöffneten Anregern und Hall eine maximale Differenz von 0 zur Kontrolle ohne diese Stimme. Der zweite Fall wurde nach dem DSP-Neustart für eine wartende Taste und vor ihrem ersten Render ausgelöst. Die untersuchte Note-vor-Polyphonie-Reihenfolge entsteht beim direkten Engine-Aufruf. Im VST3-Adapter wird der Polyphonie-Steuerpunkt vor den Noten desselben Quantums angewandt.

Fundstellen `engine/engine.cpp:450`, `engine/engine.cpp:686`, `engine/engine.cpp:714`, `engine/engine.cpp:779`, `adapter/stream_adapter.cpp:174`, `tests/test_engine.cpp:1346`.

## Testabdeckung und Texte

- **EL-R17.** Die beiden Durchgänge mit und ohne Rückkehr zu POLY messen das Gate nach beiden Releases und schließen mit einem erneuten Anschlag derselben Tonhöhe ab. Damit decken sie auch einen zurückgebliebenen Eintrag ab, der den nächsten Release verbrauchen würde. Der Test in `TestState` führt beide Moduswechsel durch den Prozessor und prüft nach dem ersten Release die gehaltenen Stimmen. Die Audiopegel zwischen den Releases stammen aus dem separaten Prüfer.
- **EL-R18.** Der direkte Vergleich prüft beide Stereokanäle über die Ausblendung und den nachfolgenden Verlauf. Die wartende Taste wird vor dem Rendern entfernt. Der Produkttest prüft ausdrücklich, dass 60 weiterhin gehalten ist und die zweite Stimme stillgelegt wird.
- **Überlauf.** Der neue Test verwendet 36 gleich hohe, verschieden nummerierte Tasten in POLY 2. Zwei Einträge fallen aus der 32er-Liste. Die ersten 32 Releases ohne ID lassen beide klingenden Stimmen stehen. Release 33 und 34 lösen sie. Die beiden restlichen Releases gehen ins Leere. Damit prüft der Test die zuvor fehlende Konkurrenz zwischen gespeicherten und klingenden Tasten gleicher Tonhöhe. Der dokumentierte Versatz zählt pro verworfenem Eintrag und kann sich bei mehreren Einträgen summieren. Die Texte beschreiben korrekt den nächsten ältesten bekannten Treffer, der stumm oder klingend sein kann.
- **Klangkompatibilität und Versionen.** Die Kurzfassung zur Sample-Gleichheit im CHANGELOG gilt zusammen mit der dort beschriebenen Ausnahme EL-R18 für die gewöhnliche Host-Reihenfolge. Produkt und Engine stehen auf 0.2.3, der Adapter auf 0.1.1. Der Produktdiff lässt Core, Adaptercode, Prozessor, Parameter, IDs sowie Klang- und Fenster-State unverändert.

## Build und Sample-Vergleich

Eigener Release-x64-Build mit Visual Studio 2026 Build Tools, MSVC 19.51 und SDK `9fad977`. Der Prüfstand lag zu Beginn als Arbeitskopie vor und wurde während der Prüfung als `72b55fc` committet. `07a503a` aktualisiert die Prüfunterlagen. Der Steinberg-Validator meldete **47 bestanden, 0 fehlgeschlagen**. CTest bestand **4 von 4** in 199,79 s (`elements.dsp`, `elements.engine`, `elements.plugin`, `elements.provenance`). Die Provenienzprüfung erfasste 47 unveränderte und 16 angepasste Upstream-Dateien.

Die drei Vergleichs-Engines stammten aus `07959fe` (0.2.0), `f3c0fe6` (0.2.1) und `0f735ee` (0.2.2) und wurden gegen denselben DSP-Kern gebaut. Je 18 Läufe von sechs Sekunden bei 32, 48 und 96 kHz ergaben in allen vier Ständen identische Stereo-Hashes. Pro Rate wurden 1, 2, 4, 8 und 16 Stimmen sowie Wechsel im Abstand von mindestens 61 Quanten geprüft. Die Eingabe enthielt einen Kanal ohne IDs, wiederholte Noten, Regler, Pitch Bend und `AllNotesOff`, mit höchstens einem Ereignis je Quantum. Die Abweichung nach einem im selben Quantum verworfenen Anschlag wurde getrennt durch EL-R18 gemessen.

Debug, natives Fenster, DAW und Hörtests waren nicht Teil dieses Laufs.
