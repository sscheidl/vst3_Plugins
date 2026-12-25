# NO RELEASE — Kekulé 0.4.1

25. Dezember 2026 · Codex · Arbeitsstand von `kekule-0.4.0` auf `9171a13`

Die Nachprüfung bestätigt die Korrekturen für die ursprünglichen Reproduktionen. Ein erneut angeschlagener Überlauf-Ton kann jedoch das ENV-Gate auch nach sämtlichen Releases offenlassen (TC-R25). Die weiteren Befunde betreffen sehr kurze Loops, grob gerundete Songpositionen und einen wiedereintretenden Edit-Abschluss.

## Nachprüfung von TC-R15 bis TC-R24

| Befund | Ergebnis und Beleg |
| --- | --- |
| TC-R15 | **Behoben.** `getProcessContextRequirements()` liefert `0x444` für Tempo, musikalische Position und Transportstatus. Der Host-Prüfer liefert die optionalen Felder entsprechend der Maske. Die Tests bestätigen, dass Tempo und Position in der Modulation ankommen. `source/processor.cpp:48`, `tests/test_plugin.cpp:196`. |
| TC-R16 | **Behoben.** MIDI-On und -Off im selben Quantum lösen einen Attack-Tick aus. Ein bereits losgelassener Bildschirmanschlag verhält sich genauso. Der Produkttest vergleicht den ENV-Wert über Blöcke von 12, 64, 333 und 2048 Samples sowie den Anschlag zwischen zwei Quanten. `modulation/modulation.cpp:116`, `modulation/modulation.cpp:164`, `source/processor.cpp:310`, `tests/test_plugin.cpp:2235`. |
| TC-R17 | **Ursprünglicher Fall behoben.** Zwei IDs derselben Tonhöhe bleiben einzeln gehalten. Auch unbekannte und negative IDs sowie Wiederanschläge sind geprüft. Die Suche vergleicht ID, Kanal und Tonhöhe. Der Übergang zwischen Überlauf und regulärer Tabelle hat eine Lücke, siehe TC-R25. `source/processor.cpp:331`, `tests/test_plugin.cpp:2264`. |
| TC-R18 | **Behoben.** In der Liste On/0, Off/120, On/24 hat das Note-off keinen Einfluss auf das zweite Note-on. Die beiden trockenen Stereoausgaben mit und ohne das ungeordnet eingereichte Note-off sind im Test identisch. Nur frühere Anschläge bestimmen den Mindestoffset eines weiteren Anschlags. `source/processor.cpp:451`, `source/processor.cpp:485`, `tests/test_plugin.cpp:2302`. |
| TC-R19 | **Behoben.** An der zuvor problematischen Grenze bleibt `8/17 − 10⁻¹⁰` im Controller und in der Engine Division 7. Die Division wird vor der Float-Konvertierung ins Ereignis geschrieben. Am Code geprüft: Der normale Rad- und Pfeiltastenschritt der drei SYNC-Raten ist `1/17` und erreicht von einer eingerasteten Position die nächste Division. Die Wheel-Inkremente werden beim Öffnen und bei SYNC-Wechsel gesetzt. `modulation/modulation.h:185`, `source/engine_bridge.h:281`, `source/editor.cpp:553`, `source/editor.cpp:987`, `tests/test_plugin.cpp:2315`. |
| TC-R20 | **Ursprünglicher Fall behoben.** Der reguläre kleine Seek wird übernommen. Der Produkttest prüft ±0,005 Viertelnoten auch ohne Sample-Zählung. Ein Seek um 24 Samples bei 48 kHz wird mit verwertbarer Sample-Zählung erkannt, unterhalb der vereinbarten 1-ms-Toleranz ohne sie bleibt er liegen. Zwei weitere Fälle sind in TC-R26 und TC-R27 beschrieben. `source/processor.cpp:382`, `tests/test_plugin.cpp:2327`. |
| TC-R21 | **Behoben.** S&H übernimmt im synchronen Tick freie Schrittnummer und Restphase. Der DSP-Test prüft den Stop und das Ausschalten von SYNC mitten im Schritt. Der Wert wechselt nach dem verbliebenen Schritt. Die Zielwerte sind positionsgebunden, und Smooth darf von der Vorgeschichte ausgehen. `modulation/modulation.cpp:203`, `tests/test_modulation.cpp:356`. |
| TC-R22 | **Normale Seiten- und Schließpfade korrigiert, Wiedereintritt offen.** Direkter Seitenwechsel, `ApplySettings` und `close` schließen die Gesten ab. Die Popup-Generation verwirft nach dem Wechsel auch eine Auswahl aus einem Menü, dessen Ring zwischenzeitlich wieder sichtbar wurde. Bei `CKnob` beendet `isEditing()` den Bewegungspfad. Der alte Wheel-Timer findet ohne neue Geste keinen aktiven Edit, und ein neuer Mouse-down verwirft ihn im SDK. Mit Wiedereintritt während des Ring-Callbacks sind zwei Abschlüsse möglich, siehe TC-R28. `source/editor.cpp:541`, `source/editor.cpp:791`, `source/editor.cpp:824`, `source/widgets.cpp:435`, SDK `vstgui/lib/controls/cknob.cpp:101`, `vstgui/lib/controls/ccontrol.cpp:204`. |
| TC-R23 | **Behoben.** Der Wert einer konstanten Route wird nach kurzem Aus und Ein erneut gesendet. Die Produkttests prüfen die Abstände 12, 1 und 0 Samples. Jede Quellen- oder Tiefenänderung setzt den letzten gemeldeten Meterwert zurück. Der Versand bleibt an den 30-ms-Takt gebunden. `source/processor.cpp:184`, `source/processor.cpp:427`, `tests/test_plugin.cpp:2363`. |
| TC-R24 | **Behoben.** Host-Automation, Controller und das Laden älterer V4-Presets normalisieren MIX an beiden eigenen Eingängen zu None. MIX als Quelle eines Zielknopfs bleibt wählbar. Die Hostliste behält die stabilen Schrittnummern und akzeptiert die Selbstzuweisung als None. `source/parameters.h:177`, `source/controller.cpp:567`, `source/processor.cpp:178`, `source/state_io.h:89`, `tests/test_plugin.cpp:2383`. |

## Neue Befunde

### TC-R25 · P2 · Ein Überlauf-Ton kann nach einem Wiederanschlag das ENV-Gate festhalten

**Nachgewiesen, fensterloser Prozessor-Test.** 256 nummerierte C4-Noten halten und G4 mit ID 900 hinzufügen. Bei voller Tabelle wird G4 als Kanal-/Pitch-Bit gespeichert. Eine der C4-Noten lösen und G4/900 erneut anschlagen. Der zweite Anschlag kommt jetzt in die nummerierte Tabelle, während sein Überlauf-Bit gesetzt bleibt. Ein Release für G4/900 entfernt nur den Tabelleneintrag. Nach allen übrigen Releases meldeten Prozessor und Modulation weiterhin Gate offen. Erst ein zweiter Release für G4/900 schloss es.

Der Fehler entsteht beim Wechsel zwischen den beiden Repräsentationen. Er geht über die dokumentierte Zusammenfassung mehrerer Überlauf-Noten derselben Tonhöhe hinaus, weil derselbe Kanal, dieselbe Tonhöhe und dieselbe ID nach einem Wiederanschlag gleichzeitig in beiden Repräsentationen stehen.

Kleinste Korrektur: Überlaufzustand von regulären unnummerierten Tasten trennen und einen bereits im Überlauf verwalteten Schlüssel bis zum Release in derselben Repräsentation halten. Den Test um einen Wiederanschlag nach Freigabe eines Tabellenplatzes ergänzen.

Fundstellen `source/processor.cpp:331`, `source/processor.cpp:345`, `source/processor.cpp:373`, `source/processor.h:156`.

### TC-R26 · P3 · Ein Loop von genau einem kurzen Host-Block kann über seine Grenze hinauslaufen

**Nachgewiesen, fensterloser Host-Test.** Bei 48 kHz und 120 BPM von Projektsample 2966 aus einen 24-Sample-Loop abspielen. Der Host liefert vor jedem Block dieselbe korrekte Startposition in Samples und Viertelnoten. Die Gleichheit mit dem letzten Blockstart wird als stehende Sample-Zählung verworfen. Da ein Umlauf nur 0,5 ms dauert, greift auch der PPQ-Fallback zunächst nicht. Die Modulation läuft deshalb weiter, bis ihr eigener Abstand groß genug für eine Korrektur ist.

Mit S&H auf 1/32 und Smooth 0 ergaben die ersten vier Durchläufe am Blockende −0,513, +0,949, +0,949 und wieder −0,513. Der Loop selbst endet noch vor dem Schrittwechsel. Die abweichenden S&H-Zielwerte entstehen erst durch den unbemerkten Umlauf.

Kleinste Korrektur: Einen wiederholten Blockstart bei aktivem, bekanntem Cycle und an der tatsächlichen Loop-Grenze als Umlauf behandeln. Bei fehlenden Cycle-Daten muss ein statischer, unbrauchbarer Sample-Zähler weiterhin vom echten Umlauf unterschieden oder die verbleibende Grenze dokumentiert werden.

Fundstellen `source/processor.cpp:385`, `source/processor.cpp:410`, `source/processor.h:82`, `modulation/modulation.cpp:206`.

### TC-R27 · P3 · Grob quantisierte Host-PPQ kann die SYNC-Ausgabe blockabhängig machen

**Nachgewiesen, fensterloser Host-Test.** Einen gleichmäßig laufenden, exakt fortschreitenden Sample-Zähler liefern, die PPQ-Position aber wie bei einem grob meldenden Host auf 1/96 Viertelnote abrunden. Die 1-ms-Prüfung kann dann auch bei stetiger Sample-Uhr wiederholt zur noch unveränderten PPQ-Position zurückspringen. Zeitpunkt und Zahl dieser Rücksetzungen hängen von der Blockgröße ab.

Nach 4800 Samples bei 120 BPM stand der Host bei 0,2 Viertelnoten. Die Modulation stand mit Blöcken zu 12 Samples bei 0,199917 und mit Blöcken zu 64 Samples bei 0,190000. Bei einem über LFO 1 modulierten Brightness-Anschlag ergab sich eine maximale Stereo-Sampledifferenz von 0,01166. Eine DAW mit dieser PPQ-Auflösung wurde nicht untersucht.

Kleinste Korrektur: Solange eine verwertbare Sample-Uhr stetig voranschreitet, auf wiederholte grobe PPQ-Werte keinen erneuten Rücksprung auslösen. Korrekturen für dauerhafte Drift sollten weiterhin möglich sein. Der fensterlose Prüfer kann eine grobe PPQ und eine echte Tempoänderung gegeneinander abdecken.

Fundstellen `source/processor.cpp:385`, `source/processor.cpp:404`, `source/processor.cpp:411`.

### TC-R28 · P3 · Bei Wiedereintritt meldet ein Ring zwei Edit-Abschlüsse

**Im Widget-Prüfer nachgewiesen, Host-Wiedereintritt nicht in einem nativen Fenster nachgestellt.** `EndDrag()` ruft `callbacks_.end` noch mit gesetztem `dragging_` auf. Ein Host-Callback kann zum Beispiel eine Fenster-State-Änderung auf der anderen Seite auslösen. Deren `EndGestures()` ruft nochmals `LetGo()` auf und sieht dieselbe Geste weiterhin aktiv. Im direkten Test mit einem wiedereintretenden `LetGo()`-Callback wurden ein Begin und zwei End gemeldet.

Kleinste Korrektur: Vor dem Aufruf des End-Callbacks beide lokalen Gestenflags löschen und für die Callback-Entscheidung den vorherigen Drag-Zustand verwenden. Die Popup-Generation kann weiter unabhängig davon ungültig werden.

Fundstellen `source/widgets.cpp:370`, `source/widgets.cpp:376`, `source/editor.cpp:384`, `source/editor.cpp:541`, `source/editor.cpp:791`.

## Weitere Prüfpunkte

- **Song und Zeit.** Der stetige Song mit verwertbarer oder konstant null gemeldeter Sample-Zählung ist in den Produkttests blockunabhängig. Das Gleiche gilt für den geprüften trockenen Audiopfad. Die Host-Zeit wird einmal je Block übergeben. Wie im SDK vorgesehen kann ein Host einen In-Block-Loop durch geteilte Blöcke genau melden. Innerhalb eines ungeteilten Blocks liefert die betrachtete Schnittstelle nur einen Zeitanker und ein Tempo. Der Test eines kleinen Seeks deckt Tempo-Rampen, Pre-Roll und Offline-Loops nicht vollständig ab. Der Prozessor verwendet denselben Transportpfad bei Echtzeit und Offline.
- **Noten und Attack.** Gleiche Nummern auf unterschiedlichem Kanal oder Pitch verwenden verschiedene Tabellenschlüssel. Die regulären nummernlosen Releases verbrauchen zuerst einen exakten Kanal-/Pitch-Bit-Treffer, ansonsten die älteste nummerierte Note dieser Kombination. Bei vermischten Nummerierungsarten ist die Reihenfolge dadurch festgelegt. `Restart()` leert beide MIDI-Repräsentationen und die Bildschirm-Tasten. `struck_` gehört zum jeweils nächsten Tick und wird beim Tick und Reset gelöscht. Ein weiterer Anschlag startet Attack vom erreichten Pegel und setzt nur LFOs mit RETRIG zurück.
- **S&H beim Stop.** Negative Songpositionen verwenden `floor` für den Schritt und eine positive Restphase. Die freie Position wird für den Folge-Tick berechnet. Endet der Schritt genau beim Stop, darf die nächste Zufallszahl an dieser Grenze erscheinen. Beim Wechsel der synchronisierten Division während des Songs werden Schritt und Phase aus der Position für die neue Division berechnet. Bei Smooth bleibt der zuletzt ausgegebene Wert die Ausgangslage des Filters.
- **Trockener Pfad und State.** Der Produkttest vergleicht trockenen Klang bei stummen Routen und aktiven Modulationsquellen und prüft den 48-kHz-Pfad gegen die Firmware-Referenz. Im Diff bleibt für Anschläge die Offset-Reihenfolge von 0.3.1 erhalten. Ein zusätzlicher Binärvergleich gegen 0.3.1 war nicht Teil dieses Laufs. Parameter-IDs und Klang-State-Version 4 bleiben erhalten. Die Testausgabe nennt jetzt korrekt 45 gespeicherte Werte. Provenienz und Modulversionen stimmen.

## Build und Umfang

Kekulé 0.4.1 im Worktree `.work/kekule-0.4.0/wt`. Die geänderten Implementierungs- und Testdateien entsprachen dem im Auftrag genannten Tree `051fe419597e4eb57f5a28383fab2e6b9c2b99cd`. Eigener Release-x64-Build mit Visual Studio 2026 Build Tools, MSVC 19.51 und dem eingebundenen SDK. Der Steinberg-Validator meldete **47 bestanden, 0 fehlgeschlagen**. CTest bestand **4 von 4 fensterlosen Zielen** (`engine`, `modulation`, `adapter`, `provenance`) in 28,01 s. Die temporäre Kopie des Plugin-Tests mit ausgelassenem `TestEditorInWindow()` und den zusätzlichen fensterlosen Prüffällen endete mit **PASS**. Kein nativer Editor, Popup im Host, DAW- oder Hörtest war Teil des Laufs.
