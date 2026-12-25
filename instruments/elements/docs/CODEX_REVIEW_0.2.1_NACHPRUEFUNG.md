# Mendelejew 0.2.1 – Nachprüfung

25. Dezember 2026 · Codex · `elements-0.1.5` · Produktstand `f3c0fe6` gegenüber `07959fe`

**Ergebnis: Freigabe zurückstellen.** Die ursprünglichen Reproduktionen für EL-R07 und EL-R09 bis EL-R12 sind behoben. Die Änderung der Hallhistorie aus EL-R08 ist dokumentiert. Die Nachprüfung hat zwei weitere Fälle gefunden, in denen ein Note-off die falsche Note beendet, sowie zwei Randfälle bei ausblendenden Stimmen.

## Nachprüfung der sechs Befunde

| Befund | Ergebnis | Beleg |
| --- | --- | --- |
| EL-R07 | Behoben | Den Zug um einen Pixel nach oben im gleichen Messaufbau wiederholt: 724 px vorher und nachher, kein nativer Größenaufruf und keine Host-Anfrage. Ein größerer Zug brachte die Breite über eine Host-Anfrage von 724 auf 712 px. Verwendet wurde ein instrumentiertes Win32-Kindfenster in einem unsichtbaren Test-Parent. `source/editor.cpp:465`. |
| EL-R08 | Dokumentiert | README und CHANGELOG beschreiben korrekt, dass der Hall schon unter SPACE 0,1 gespeist wird und beim Aufdrehen eine abweichende Fahne auf beiden Kanälen liefern kann. Die anschließende Aussage zur Sample-Gleichheit ab 0,1 setzt auch eine gleiche Hallvorgeschichte voraus. Eine darüber angeschlagene Folge-Note kann zusammen mit der abweichenden alten Fahne ausgegeben werden. `README.md:270`, `CHANGELOG.md:27`. |
| EL-R09 | Ursprünglicher Fall behoben | Im Prozessor blieben nach dem Note-off für ID 11 die Töne mit ID 12 gehalten. Gemessen wurden −18,60 dB in MONO und −13,94 dB in POLY 2. Ein Note-on mit Velocity 0 für ID 11 hatte dasselbe Ergebnis. Die Kanäle bleiben getrennt. Siehe EL-R13 und EL-R14 für weitere ID-Fälle. `source/processor.cpp:287`, `engine/engine.cpp:467`. |
| EL-R10 | Ursprünglicher Ablauf behoben | Tasten 60 und 64, ein Quantum Mono, zurück auf POLY 2, Taste 67. Nach der Ausblendung waren zwei Tasten gehalten. Nach dem Loslassen von 67 blieb Taste 60 gehalten. Der Produkttest vergleicht den Anschlag von 67 nach Ende des Fades Sample für Sample mit einer unbenutzten Stimme. Siehe EL-R15 und EL-R16 für Abbruch und Wiederbelegung. `engine/engine.cpp:182`, `engine/engine.cpp:652`. |
| EL-R11 | Behoben | Beim ursprünglichen Fehlerreiz auf Stimme 0 und unmittelbaren Wiederanschlag der gesunden Stimme 1 lag der Spitzenwert wieder bei 0,4256. Im 0.2.0-Prüfer waren es ohne vorgeschaltetes Schließquantum rund `8,1e-11`. Die gesunde Stimme behält ihr tatsächlich übergebenes Gate und der Anschlag bekommt bei offenem Gate das erforderliche Schließquantum. `engine/engine.cpp:219`, `engine/engine.cpp:623`. |
| EL-R12 | Behoben | `Render` verwendet eine Patch-Kopie pro Quantum. `TestGuardLeavesOtherVoices` prüft mit Nicht-Default-Reglern und aktivem Hall, dass die gesunde Stimme trotz injiziertem Fehler einschließlich Folgeanschlag Sample für Sample wie die fehlerfreie Kontrolle klingt. Die gemessene maximale Differenz war 0. `engine/engine.cpp:542`, `tests/test_engine.cpp:1056`. |

## Neue Befunde

### EL-R13 · P2 · Reservierte negative VST3-Noten-IDs fallen auf dieselbe Taste

**Nachgewiesen, Prozessor-Test in MONO und POLY 2.** Der Prozessor normalisiert jede negative ID auf −1. Die Engine verwendet ebenfalls das Vorzeichen als Kennzeichen für „keine ID“. VST3 verwendet −1 als Sentinel und reserviert −10000 bis −1000 für von Plug-ins vergebene IDs. Auch das SDK-Beispiel `note_expression_synth` erzeugt Note-on und Note-off mit IDs aus diesem Bereich. Werden zwei solche Events gleicher Tonhöhe und desselben Kanals zugestellt, werden sie wieder zu einem Tastenanschlag zusammengefasst.

Reproduktion: C4 mit ID −1000, dann C4 mit ID −1001, dann nur Note-off für −1000. In beiden Modi verblieben null gehaltene Tasten und der gemessene Ausklang lag bei −81,23 dB. Mit IDs 11 und 12 blieb eine Taste gehalten. Der Velocity-0-Pfad zeigte denselben Fehler.

Kleinste Korrektur: Lediglich −1 als fehlende ID behandeln und die übrigen zulässigen IDs bei der Weitergabe und in beiden Schlüsselfunktionen erhalten. Den Prozessor-Test mit einer ID aus dem reservierten Bereich ergänzen.

Fundstellen `source/processor.cpp:287`, `engine/engine.cpp:157`, `engine/engine.cpp:164`, SDK `pluginterfaces/vst/ivstevents.h:31` und `public.sdk/samples/vst/note_expression_synth/source/note_expression_synth_ui.cpp:309`.

### EL-R14 · P2 · Ein später Note-off ohne ID kann die gleich hohe Ersatznote lösen

**Nachgewiesen, Engine-Test.** In POLY 2 C4 mit ID 11, C4 mit ID 12 und danach G4 mit ID 13 spielen. G4 übernimmt die Stimme von ID 11. Ein später Note-off mit ID 11 wird korrekt ignoriert. Liefert der Host den Note-off für die ursprüngliche C4 wie im unterstützten Fallback ohne ID, findet die Engine nur noch die klingende ID 12 und schließt deren Gate. Im Prüfer fiel die Zahl der gehaltenen Tasten dadurch von zwei auf eins. Dieselbe strukturelle Lücke besteht, wenn der Mono-Puffer die ältere gleich hohe Taste beim Überlauf verworfen hat.

Kleinste Korrektur: Für die ID-losen Releases die Reihenfolge der noch ausstehenden Tastendrücke auch nach Stimmenverlust begrenzt festhalten. Ein der verdrängten Note zugeordnetes Release verbraucht deren Eintrag, ohne eine gehaltene Stimme zu lösen. Für einen Überlauf dieses Speichers ist eine definierte Rückfallregel nötig. Die Zuordnung ohne ID bleibt bei beliebig vertauschten Releases grundsätzlich mehrdeutig.

Fundstellen `engine/engine.cpp:207`, `engine/engine.cpp:219`, `engine/engine.cpp:454`, `engine/engine.cpp:483`, `engine/engine.cpp:497`.

### EL-R15 · P3 · Das Verwerfen einer wartenden Taste verändert den alten Fade

**Nachgewiesen, Engine-Test bei 48 kHz.** Taste 64 blendet aus, während Taste 91 auf derselben Stimme wartet. Beim Vormerken überschreibt `Strike` bereits Note und Velocity der Stimme. Solange `strike_pending` gesetzt ist, hält der Renderpfad Pitch und Stärke des alten Tons fest. `AllNotesOff`, erneutes Herunterschalten oder der Guard löschen `strike_pending`. In den folgenden Fade-Quanten werden Pitch und Stärke dadurch aus der verworfenen Taste berechnet. Die verworfene Taste schlägt korrekt nicht an, retunt aber den noch ausblendenden DSP.

Verglichen mit demselben Fade ohne die zwischenzeitlich vorgemerkte Taste 91 betrug die maximale Sample-Differenz rechts 0,0312 nach `AllNotesOff`, 0,0312 nach erneutem Herunterschalten und 0,0218 bei injiziertem Guard. In allen drei Fällen wurde die ausblendende Stimme regulär stillgelegt.

Kleinste Korrektur: Vorgemerkte Taste, Velocity und ID von den Daten des ausblendenden Tons getrennt halten. Die Daten erst nach dem Fade an den neu gestarteten DSP übergeben. So kann das Verwerfen den alten Ton weder umstimmen noch seine Stärke ändern.

Fundstellen `engine/engine.cpp:219`, `engine/engine.cpp:243`, `engine/engine.cpp:369`, `engine/engine.cpp:574`, `engine/engine.cpp:589`, `engine/engine.cpp:630`.

### EL-R16 · P3 · Eine losgelassene wartende Taste kann weiter den einzigen freien Platz belegen

**Nachgewiesen, Engine-Test.** Den Ablauf von EL-R10 mit 60, 64, Mono, POLY 2, 67 starten. Noch während des Fades 67 loslassen und Taste 69 drücken. Die wartende Stimme hat jetzt ein geschlossenes logisches Gate. Wegen `strike_pending` gilt sie weiterhin als belegt. Die freie-Stimme-Suche überspringt sie und der letzte Zweig stiehlt die ältere, weiterhin gehaltene Taste 60. Nach Ende des Fades gab es nur eine gehaltene Taste und nach Note-off 69 keine mehr. Im Kontrolllauf ohne diesen zusätzlichen Wechsel blieb 60 gehalten.

Kleinste Korrektur: Eine ausblendende Stimme mit losgelassener vorgemerkter Taste für einen neuen Anschlag berücksichtigen, bevor eine gehaltene Stimme gestohlen wird. Falls kein weiterer Anschlag kommt, kann der bereits vorgemerkte kurze Tap wie bisher ein Quantum erklingen.

Fundstellen `engine/engine.cpp:171`, `engine/engine.cpp:182`, `engine/engine.cpp:197`, `engine/engine.cpp:207`, `engine/engine.cpp:474`.

## Weitere Prüfpunkte

- **Tasten und Mono.** Tonhöhe und Kanal zusätzlich zur ID unterscheiden auch die Töne eines Hosts mit konstant ID 0. Der Prozessor bildet Kanäle außerhalb 0–15 auf 0 ab und nutzt intern Kanal 16 für die Bildschirmtasten. Ein Note-on mit Velocity 0 nimmt denselben Release-Pfad wie ein Note-off. Ein gültiger, vollständig übereinstimmender Schlüssel lässt sich nach dem Release erneut einsetzen. Ein verspäteter Release mit der exakten ID einer gestohlenen Note trifft nichts, solange der Schlüssel noch nicht neu vergeben ist. In Mono bleibt die Liste auf 16 Tasten begrenzt und entfernt bei Überlauf die älteste. Release der aktuellen Taste fällt auf Schlüssel und Velocity der zuletzt gehaltenen zurück. Der Wechsel zurück zu Mono übernimmt den gesamten Schlüssel von Stimme 0.
- **Stimmenwahl.** Auf einem Kanal ohne Nummern hat eine frei gewordene Stimme derselben Tonhöhe weiterhin denselben Schlüssel. Der erste Suchschritt greift daher vor der neuen Tonhöhenregel. Die neue Regel nimmt bei einem neu nummerierten Anschlag den zuletzt verwendeten freien Resonator derselben Tonhöhe. Der Sample-Vergleich mit 0.2.0 schließt wiederholte Tasten sowie reguläre Stimmenzahlwechsel ein. Bei gleichzeitigen gleich hohen Tasten oder während der Ausblendung darf die neue Wahl abweichen.
- **Warten und Gate.** Ein regulärer Release während des Wartens lässt den Tap am Ende des Fades für ein Quantum anschlagen. Beim Überschreiben des Platzes bleibt nur der zuletzt vorgemerkte Anschlag. `Reset` räumt die Stimme und ihre Vormerkung auf. `AllNotesOff`, Herunterschalten und Guard unterdrücken den vorgemerkten Anschlag. Die Fade-Verarbeitung kommt vor der Quiet-Retirement und kann die Taste deshalb vorher nicht unbemerkt verlieren. EL-R15 und EL-R16 betreffen die verbleibende Fade-Ausgabe und die nächste Zuteilung.
- **Guard.** Im normalen DSP-Pfad entspricht `last_gate` der tatsächlich übergebenen Gate-Stufe. Nach einem Guard-Reset kennt nur der neu gestartete Part bereits ein geschlossenes Gate. Bei einem gesunden Part führt ein noch offenes Gate deshalb zum erforderlichen Schließquantum. Der separate interne DSP-Panic-Pfad kann vor der Gate-Auswertung zurückkehren. Ein solcher Fall trat in den gültigen Testsequenzen nicht auf. Stimme 0 erhält nach einem Restart weiterhin kein gesondertes Idle-Quantum, auch wenn sie unmittelbar wieder angeschlagen wird. Die Nachprüfung legt hierfür keine Änderung des bisherigen Mono-Anschlags fest.
- **Sample-Vergleich.** Ein eigener Prüfer verglich 18 Läufe von je sechs Sekunden mit der aus `07959fe` gebauten Engine. Getestet wurden 32, 48 und 96 kHz, je fünf feste Stimmenzahlen und ein Lauf mit Wechseln im Abstand von mindestens 61 Quanten. Die Eingangsdaten enthielten nummernlose Noten auf einem Kanal, wiederholte Tonhöhen, Regler, Pitch Bend und `AllNotesOff`. Alle Stereo-Hashes stimmten überein. Das deckt weder die neuen ID- und Kanalwege noch einen Stimmenwechsel mitten im Fade ab.
- **Echtzeit.** Die Listen, Suchläufe und Patch-Kopie sind fest begrenzt. Die Engine- und Adapter-Tests zählen nach `Prepare()` keine Allokation im getesteten Audio-Pfad. `EngineEvent` wächst im x64-Layout von 8 auf 12 Byte, der auf 8 Byte ausgerichtete Queue-Eintrag von 16 auf 24. Bei 1024 Notenplätzen und 25 Queues à 256 Kontrollplätzen entspricht das 58 KiB zusätzlichem reserviertem Event-Speicher pro Instanz. Der Speicher wird bei Prepare reserviert.
- **Tests und Dokumentation.** `TestNoteKeys` prüft nummerierte und unnummerierte gleiche Tonhöhen, Kanaltrennung, den Fallback auf die älteste Taste und die Wiederverwendung einer freien Stimme. Der Block in `TestState` prüft den realen Prozessorpfad in POLY 2. MONO und Velocity 0 wurden separat geprüft. `TestVoiceWantedWhileFading` prüft den Anschlag ab Ende des Fades und das Ausbleiben des Anschlags nach erneutem Herunterschalten. Die alte Fade-Wellenform und die erneute Wahl nach Release fehlten. `TestGuardLeavesOtherVoices` prüft die Stille der ersten Stimme vor der Injektion und die komplette Stereo-Gleichheit der gesunden Stimme im Vergleichslauf. „The guard has never acted in any test“ im CHANGELOG sollte sich auf Läufe ohne Fehlerinjektion beziehen. Versionsangaben für Produkt und Engine 0.2.1 sowie Adapter 0.1.1 stimmen mit Build und Headern überein. Die State- und Parameterdateien liegen außerhalb des Produktdiffs.

## Build und Umfang

Release x64 mit Visual Studio 2026 Build Tools, MSVC 19.51 und dem eingebundenen SDK `9fad977`. Der Prüfstand lag anfangs als Arbeitskopie vor und wurde während der Prüfung als `f3c0fe6` committet. `0fa231b` ergänzt die Prüfunterlagen. Der Steinberg-Validator meldete **47 bestanden, 0 fehlgeschlagen**. CTest bestand **4 von 4** (`elements.dsp`, `elements.engine`, `elements.plugin`, `elements.provenance`) in 191,46 s. Die Provenienzprüfung verglich 47 unveränderte und 16 angepasste Upstream-Dateien. Die zusätzlichen Engine-, Prozessor- und Resize-Prüfer liefen in temporären Build-Verzeichnissen. Debug, DAW, Optik und Hörtests waren nicht Teil dieses Laufs.
