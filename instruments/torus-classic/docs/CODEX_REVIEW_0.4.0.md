# NO RELEASE — Kekulé 0.4.0 (Modulation)

25. Dezember 2026 · Codex · Arbeitsstand von `kekule-0.4.0` auf `9171a13`

Kekulé meldet dem VST3-Host keinen Bedarf an Tempo, Songposition und Transportstatus (TC-R15). Ein Host, der nur angeforderte Daten liefert, kann die neue Song-Synchronisation deshalb nicht bedienen. Die Hüllkurve hat zudem reproduzierbare Fehler bei kurzen Anschlägen und bei überlappenden Noten gleicher Tonhöhe. Der Release-Build und die fensterlosen Prüfungen waren erfolgreich.

## Befunde

### TC-R15 · P1 · Kekulé fordert die Daten für SYNC beim VST3-Host nicht an

**Nachgewiesen, Host-Schnittstelle.** `Processor::ReadTransport` nutzt `kTempoValid`, `kProjectTimeMusicValid` und `kPlaying`. Der geerbte Aufruf `getProcessContextRequirements()` liefert im Prüfer `0x0`. Der SDK-Default fordert damit keine der drei Angaben an. Liefert ein Host nur angeforderte Felder, laufen die synchronisierten Quellen frei mit 120 BPM. Der derzeitige Test-Host befüllt die Felder direkt und kann den Fehler deshalb nicht finden.

Kleinste Korrektur: Vor dem ersten Setup `needTempo().needProjectTimeMusic().needTransportState()` setzen und die drei Flags im Host-Test abfragen. Die Fallbacks für fehlende Felder bleiben sinnvoll.

Fundstellen `source/processor.cpp:48`, `source/processor.cpp:330`, SDK `public.sdk/source/vst/vstaudioeffect.cpp:182`, `pluginterfaces/vst/ivstaudioprocessor.h:417`, `tests/test_plugin.cpp:243`.

### TC-R16 · P2 · Kurze MIDI- und Bildschirmanschläge haben verschiedene ENV-Dauern

**Nachgewiesen, fensterloser Host-Test.** Bei 48 kHz landen MIDI-Note-on auf Sample 1 und Note-off auf Sample 2 im selben Quantum. Der Adapter verdichtet die beiden Gate-Punkte auf „aus“ und liefert sie vor dem Note-on. `NoteOn` stellt zwar auf Attack, `TickEnvelope` wechselt bei geschlossenem Gate aber vor dem ersten Attack-Schritt wieder in Release. Der Prüfer registrierte einen Resonatoranschlag und ENV 0. Mit Note-off auf Sample 13 betrug ENV 0,0395. Ein bereits vor dem nächsten Block losgelassener Bildschirmanschlag hält das Gate dagegen bis zum Folgeblock. Derselbe Tap ergab ENV 0,0396 nach 12 Samples und 0,7572 nach 2048 Samples.

Kleinste Korrektur: Einen vom Engine-Pfad akzeptierten Anschlag für mindestens ein Quantum in Attack auswerten. Ein bereits losgelassener Bildschirmanschlag kann als solcher in den Block übernommen werden, damit seine ENV-Dauer vom Quantum abhängt. Ein späteres Note-off soll weiter nur das ENV-Gate schließen.

Fundstellen `source/processor.cpp:293`, `source/processor.cpp:320`, `adapter/stream_adapter.cpp:138`, `adapter/stream_adapter.cpp:164`, `source/engine_bridge.h:62`, `modulation/modulation.cpp:107`, `modulation/modulation.cpp:154`.

### TC-R17 · P2 · Ein Note-off schließt ENV trotz einer weiteren gehaltenen VST3-Note

**Nachgewiesen, fensterloser Host-Test.** C4 mit `noteId=11`, dann C4 mit `noteId=12` auf demselben Kanal und anschließend nur Note-off für ID 11. Beide Resonatoranschläge kommen an, aber ENV geht beim Note-off in Release, obwohl ID 12 weiter gehalten wird. Mit demselben Ton auf zwei Kanälen blieb das Gate im Kontrolllauf offen. Das Kanal-/Pitch-Bitset trennt Kanäle, fasst jedoch selbst dann zwei unabhängige Noten zusammen, wenn der Host sie ausdrücklich per ID unterscheidet.

Kleinste Korrektur: Gültige VST3-Noten-IDs für die Gate-Buchhaltung auseinanderhalten, mit einem begrenzten, vorab reservierten Speicher. Ohne ID kann die bisherige Kanal-/Pitch-Regel gelten. Der Resonatorpfad braucht dafür weiterhin kein Note-off.

Fundstellen `source/processor.cpp:393`, `source/processor.cpp:414`, `source/processor.cpp:434`, `source/processor.h:149`, SDK `pluginterfaces/vst/ivstevents.h:43`.

### TC-R18 · P3 · Ein rückwärts gelieferter Event-Offset kann den trockenen Klang ändern

**Nachgewiesen, fensterloser Host-Test.** In einem Block in dieser Listenreihenfolge Note-on 60 bei 0, Note-off 60 bei 120, Note-on 72 bei 24 senden. Ein gültiges Note-off schiebt nun `previous` auf 120, wodurch der folgende Anschlag ebenfalls erst bei 120 landet. Bei deaktivierter Modulation wich der rechte Kanal ab Sample 24 von der Kontrolle ohne Note-off ab. In 0.3.1 wurde das Note-off vor der Offset-Berechnung übersprungen. Dieser Randfall ist relevant für die Zusage zur Klanggleichheit bei ungeordneten Hostlisten.

Kleinste Korrektur: Den monotonen Offset für Resonatoranschläge getrennt von der Reihenfolge der Gate-Ereignisse führen.

Fundstellen `source/processor.cpp:406`, `source/processor.cpp:418`, `source/processor.cpp:431`; zum Vergleich `9171a13:instruments/torus-classic/source/processor.cpp`, `ReadEvents`.

### TC-R19 · P3 · Im SYNC-Modus kann das Mausrad die Rate nicht weiterschalten

**Am Code und durch fensterlose Rechenprobe nachgewiesen.** Die drei Rate-Knöpfe behalten einen Mausradschritt von 0,01. `valueChanged` rastet bei SYNC auf die Mitte einer der 17 Divisionen ein und die Controller-Rückmeldung schreibt die Mitte in den Knopf zurück. Ein gewöhnlicher Radschritt bleibt in jeder der 17 Positionen innerhalb derselben Division. Eine zusätzliche Präzisionskante betrifft Host-Automation: Bei `8/17 − 10⁻¹⁰` zeigt die Double-Abbildung Division 7, die vor der DSP-Abbildung auf Float gerundete Rate ergibt Division 8.

Kleinste Korrektur: Bei aktivem SYNC für Tastatur und Mausrad in Divisionen weiterschalten. Für Host-Werte die Division, wie schon bei Tune, aus dem Double ermitteln und zusammen mit dem kontinuierlichen Wert transportieren.

Fundstellen `source/editor.cpp:437`, `source/editor.cpp:837`, `source/editor.cpp:979`, `source/controller.cpp:320`, `source/engine_bridge.h:258`, `modulation/modulation.cpp:126`, SDK `vstgui/lib/controls/cknob.cpp:231`.

### TC-R20 · P3 · Kleine Sprünge bleiben im Song-Clock-Vergleich dauerhaft liegen

**Nachgewiesen, fensterloser Host-Test.** Während der Wiedergabe bei 120 BPM die gemeldete Position an einer Blockgrenze um 0,005 Viertelnoten vorsetzen und danach bei gleichem Tempo weiterspielen. Die Abweichung betrug auch eine Viertelsekunde später noch exakt 0,005. Der Code übernimmt die Position erst oberhalb von 0,01; bei gleichbleibendem Tempo wächst dieser Fehler nicht. Bei einer 1/32-Division entsprechen 0,005 bereits 4 % des Zyklus. Ein zurückgemeldeter Positionssprung derselben Größe wirkt entsprechend auch dann nicht, wenn er eine Schrittgrenze überschreitet.

Kleinste Korrektur: Erkannte Seeks und Loops unabhängig von der Toleranz übernehmen. Für Hosts ohne verlässliches Sprungsignal die Toleranz an Zeitauflösung und Host-Jitter binden oder die verbleibende Phasenabweichung in der Zusage im README nennen.

Fundstellen `source/processor.cpp:330`, `source/processor.cpp:352`, `source/processor.h:82`, `README.md:266`.

### TC-R21 · P3 · S&H springt bei Transportstopp und spielt mit Glättung nicht exakt positionsabhängig

**Nachgewiesen, fensterloser DSP-Test.** Mit SYNC, Viertel-Division und Smooth 0 startet S&H bei Beat 8 mit 0,2103. Beim Stoppen springt es im nächsten Tick auf −0,5127, obwohl der laufende Schritt gerade begonnen hat. Der freie Zweig verwendet dafür den separat bei null gestarteten Schrittzähler. Mit Smooth 100 % ergab Beat 8 direkt angesprungen 0,2103 und nach einem Tick bei Beat 7 zunächst 0,5449. Der gehashte Zielwert ist positionsgebunden; der geglättete Ausgang enthält die Vorgeschichte. Das betrifft die Aussage, ein Loop wiederhole sich exakt.

Kleinste Korrektur: Beim Wechsel in den freien Lauf Schritt und Restphase aus dem synchronisierten Zustand übernehmen. Im README die Wiederholbarkeit auf die S&H-Zielwerte beziehen, solange Smooth den Vorzustand bewusst beibehält.

Fundstellen `modulation/modulation.cpp:191`, `modulation/modulation.cpp:211`, `README.md:266`.

### TC-R22 · P3 · Ein Seitenwechsel kann eine Geste auf der ausgeblendeten Seite offenlassen

**Codepfad nachgewiesen, tatsächlicher Host-Ablauf nicht nachgestellt.** Einen Ring ziehen und per Host-Window-State die andere Seite laden. `ApplySettings` ruft `ShowPage` direkt auf. Das beendet den Drag nicht. VSTGUI kann Mausbewegungen weiter an die gespeicherte Mouse-down-View liefern, obwohl sie verborgen ist. Beim direkten Seitenwechsel schließt `SetPage` Ring-Gesten, aber keine offenen `CKnob`-Edits. Eine noch offene Quellenliste prüft beim Ergebnis nur `isAttached()`. Nach `setVisible(false)` bleibt der Ring angehängt und kann einen Edit der nun verborgenen Seite auslösen. Beim regulären Schließen entfernt der Frame die Views und die Prüfung auf `isAttached` unterbindet den späteren Popup-Callback.

Kleinste Korrektur: Die Gesten der alten Seite vor beiden Seitenwechselwegen abschließen und die Auswahl aus einem ausgeblendeten oder inzwischen gewechselten Popup verwerfen. Ein Fensterwechsel sollte denselben Abschluss nutzen wie `close()`.

Fundstellen `source/editor.cpp:521`, `source/editor.cpp:540`, `source/editor.cpp:763`, `source/editor.cpp:791`, `source/widgets.cpp:424`, SDK `vstgui/lib/cviewcontainer.cpp:1104`.

### TC-R23 · P3 · Nach kurzem Aus- und Einschalten kann der Modulationspunkt fehlen

**Meter-Ausgabe nachgewiesen, Anzeige am Code nachvollzogen.** Brightness mit konstantem Wheel-Wert modulieren und auf den ersten Meter-Punkt warten. Die Tiefe zwölf Samples lang auf null und dann vor dem nächsten 30-ms-Meterlauf auf den alten Wert setzen. Der Test-Host erhielt auch danach nur den ursprünglichen Punkt. Beim Ausschalten leert die Oberfläche `has_value_`. Der Prozessor bemerkt das ausgeschaltete Intervall in `WriteMeters` nicht und unterdrückt die unveränderte Zahl. Bei konstanten Quellen bleibt der Punkt daher bis zur nächsten ausreichend großen Wertänderung aus.

Kleinste Korrektur: Das Gültigkeitsflag des veröffentlichten Werts beim Ende einer Route im Renderpfad löschen oder eine erneute Meldung beim Aktivieren vormerken, unabhängig vom periodischen Meter-Abruf.

Fundstellen `source/processor.cpp:364`, `source/processor.cpp:372`, `source/widgets.cpp:517`, `tests/test_plugin.cpp:2137`.

### TC-R24 · P3 · Der Host kann für einen MIX-Eingang eine unwirksame Selbstquelle speichern

**Am Code nachgewiesen.** Über den generischen Host-Parameterdialog „Mix A Source“ oder „Mix B Source“ auf „MIX“ setzen oder einen V4-State damit laden. Der Controller bietet alle neun Quellen an, der State-Leser speichert den MIX-Schritt, und `SetSource` kann ihn im Ring anzeigen. Der DSP setzt ihn korrekt auf None. Damit kann bei einem Produkt-Mix ein angezeigter und gespeicherter Eingang den Ausgang unerwartet auf null drücken. Das eigene Popup blendet MIX bereits korrekt aus.

Kleinste Korrektur: Selbstzuweisungen im Controller und beim State-Laden auf None normieren. Die bestehenden Quellennummern können erhalten bleiben.

Fundstellen `source/controller.cpp:472`, `source/controller.cpp:521`, `source/state_io.h:78`, `source/widgets.cpp:331`, `source/widgets.cpp:352`, `modulation/modulation.cpp:98`.

## Weitere Prüfpunkte

- **Trockener Pfad und Grundwerte.** Ohne jemals aktive Route schreibt `Render` keine zusätzlichen DSP-Zielwerte. Der Vergleich „ruhig gegen 519 Änderungen ohne aktive Route“ nutzt zweimal 0.4.0. Die unveränderte Firmware-Referenz deckt den trockenen 48-kHz-Pfad zusätzlich ab. Im Code stimmen die Zielwertaufrufe und ihre relative Reihenfolge für geordnete Noten mit 0.3.1 überein. Modell- und Stimmenwechsel setzen die Grundwerte im Parameter-Manager nicht zurück. Der Restart springt zuerst auf die gespeicherten Grundwerte, und der erste aktive Tick liest sie zurück. Automation im selben Quantum aktualisiert `base_` vor dem Rendern. Tune nutzt seine eigenen drei Felder und die Rundung des Summenwerts. Damping addiert in Parametersicht und subtrahiert am Engine-Target. Nach dem Abschalten wird der exakte Grundwert einmal als Ziel gesetzt. Der aktuelle geglättete Zustand und die Resonatorhistorie können dabei von einer Folge abweichen, die durchgehend ohne Modulation lief.
- **Adapter und Reise durch den Song.** Die 49 Brücken-Indizes passen in 64 Control-Queues und in das Byte. Pro Quantum gewinnt der letzte Wert je Index. Die Queue ersetzt bei Überlauf einen wartenden Zwischenpunkt. Tempo und Position liegen vor dem Playing-Schalter, Controls vor Note-ons. Die Positionskodierung nutzt vorzeichenbehaftete 64-Beat-Abschnitte über einen UInt16-Offset mit Floatauflösung von ungefähr 0,000004 Beat für den Rest. Negative Positionen nutzen `floor`. NaN wird im Prozessor als ungültige Songposition ausgesondert. Bei normalen ganzzahligen Host-Raten zählt der Adapter rational. Die Float-Tempoquantisierung steckt sowohl im Modulations- als auch im Prozessorzähler. Wenn deren gemeinsame Abweichung zur gemeldeten Hostposition über 0,01 steigt, löst sie einen Resync aus. Rundung der Hostrate auf 0,0001 Hz, Rundung im Positionsereignis, Ausrichtung auf das nächste Quantum sowie die getrennten Double-Summen sind weitere kleine Abweichungsquellen. Die aktuelle Gegenprüfung misst nur die Prozessorprognose. Ein verspäteter oder grob gerundeter gemeldeter Wert kann daher eine ungenaue Korrektur auslösen oder unter der Toleranz bleiben. Ein Tempowechsel innerhalb des Blocks wird ab dem nächsten gemeldeten Block berücksichtigt. Fehlt das Tempo, gilt der vereinbarte Fallback 120 BPM. Bei gesetzter Position und klarem `kPlaying` läuft SYNC frei. Eine belastbare Aussage zur Drift über lange variable Tempospuren fehlt.
- **Normale Gate-Pfade und Neustart.** Note-offs in einem Parameter-Flush werden für das nächste renderbare Quantum vorgemerkt. Ein verworfener alter Bildschirmanschlag setzt das Gate nicht. Bildschirm- und MIDI-Haltebits werden bei State-Übernahme und Aktivierung zurückgesetzt. Bildschirm-Releases folgen den Strike-Zählern auch bei zu kleinem Host-Output. Der Test mit zwei MIDI-Kanälen löst nur den entsprechenden Kanal. Der dokumentierte Fall eines Hosts ohne Note-offs bei Transportstopp hält die Hüllkurve offen.
- **Quellen und Echtzeit.** Die festen Schleifen, Arrays, das Delay zwischen vorwärts und rückwärts gelesenen Modulationswerten, der Clamp des Mixers und der S&H-Hash sind deterministisch. Reset setzt Phasen, Hüllkurve, Quellenwerte und Zufallsfolge vor dem Anwenden der Einstellungen zurück. Die Attack-Phase ist linear. Decay, Release und Smooth verwenden exponentielle Annäherungen. `/fp:precise` ist für die Modulationsbibliothek aktiv. Die DSP- und fensterlosen Plugin-Tests zählen im geprüften Audio-Pfad keine Allokation. Die VST3-Meter werden über den optionalen Host-Ausgang für Parameteränderungen mit Zeitstempel im Block gesendet. `kIsReadOnly` und fehlendes `kCanAutomate` passen zu den DSP-Ausgaben. Ein Host ohne Queue erhält keinen Anzeigepunkt. Eingehende Meter-IDs liegen außerhalb des Prozessor-Parameterbereichs.
- **State, Flags und GUI-Code.** V4 speichert 45 Werte. V1 bis V3 migrieren auf die jeweiligen alten Grundparameter und ausgeschaltete Modulation. Der State-Leser validiert vollständige Werte und rastet die Listen und Schalter ein. Wheel, Aftertouch und die Meter gehören nicht zum Sound-State. Window-State V3 fügt die Seite hinzu. Die Rate-Texte folgen den Sync-Flags des Controllers. Der Ring trennt Klick und Drag über die Bewegungsschwelle, behandelt Strg-Klick und Rad als eigene Editiergesten und beendet Drags bei Mouse-up oder Cancel. Der Ergebnis-Callback hält Ring und Menü für die Popup-Dauer am Leben. `ForgetViews` leert die neuen geliehenen View-Zeiger. Bogen und Punkt folgen dem Winkelbereich des Knobs.
- **Versionen und Texte.** Produkt und Shell 0.4.0, Engine 0.2.1, Adapter 0.2.2 und Modulation 0.1.0 stimmen in den Komponentenangaben und Versionsprüfungen überein. README, CHANGELOG, Planung und DAW-Liste beschreiben die neuen Ziele, Seiten und States. Der Satz „The fastest LFO is 20 Hz“ (`README.md:279`) sollte „unmodulated free-running LFO“ sagen. Rate-Modulation kann 20 Hz auf 160 Hz erhöhen, und SYNC hängt zusätzlich vom Tempo ab. Die Statuszeile von `TestState` nennt noch V3 mit elf Werten (`tests/test_plugin.cpp:1652`), während der Test V4 mit 45 Werten und Migration aus V1 bis V3 prüft.

## Verifikation und fehlende Tests

Release x64 mit Visual Studio 2026 Build Tools, MSVC 19.51 und dem SDK des Haupt-Checkouts. Der Steinberg-Validator meldete **47 bestanden, 0 fehlgeschlagen**. CTest bestand **4 von 4 fensterlosen Zielen** (`engine`, `modulation`, `adapter`, `provenance`). Die Provenienzprüfung erfasste 73 Dateien. Der native Editor-Test ist der letzte Aufruf im mitgelieferten Plugin-Test. Ich habe den CTest-Lauf des Originaltargets abgebrochen, nachdem ich diesen Aufruf gefunden hatte. Eine temporäre Release-Kopie mit den restlichen Plugin-Tests und den zusätzlichen fensterlosen Prüffällen endete mit **PASS**. Geprüft wurde der uncommittete Arbeitsstand einschließlich der neuen Modulationsquellen.

Die Blockgrößen-Tests prüfen die Sample-Gleichheit bei 48, 44,1 und 96 kHz mit festem Songtempo und ohne laufenden Song. Der Transporttest gibt Context-Felder ohne vorherige Anforderung weiter. Der Gate-Test verwendet längere, verschieden hohe MIDI-Noten. Der Meter-Test lässt eine deaktivierte Route mindestens einen Meter-Abruf lang ausgeschaltet. Diese Grenzen erklären, warum die entsprechenden Prüfungen trotz der Befunde durchlaufen.

Für die Nachprüfung fehlen vor allem Tests mit einem Host, der den Context auf die angeforderten Flags begrenzt, mit überlappenden Note-IDs und Note-ons samt Note-off im selben Quantum, mit Bildschirm-Taps bei verschiedenen Blockgrößen, mit Tempoänderungen im Block und langen Tempoverläufen, mit kleinen Seeks und S&H über Loop- und Stop-Grenzen, mit SYNC-Radschritten sowie mit einem Aus- und Einschalten zwischen zwei Meter-Abrufen. Ein direkter Binärvergleich gegen 0.3.1 war nicht Teil dieses Laufs.

Die native Oberfläche, das Popup im Host, DAW-Integration, Hörvergleich und ein neuer Lastbenchmark bleiben außerhalb dieser Prüfung.
