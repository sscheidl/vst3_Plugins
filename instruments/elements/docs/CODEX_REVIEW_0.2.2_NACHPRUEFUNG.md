# Mendelejew 0.2.2 – zweite Nachprüfung

25. Dezember 2026 · Codex · `elements-0.1.5` · Produktstand `0f735ee` gegenüber `f3c0fe6`

**Ergebnis: Freigabe zurückstellen.** Die vier ursprünglichen Reproduktionen für EL-R13 bis EL-R16 bestehen. Nach einem Mono-Rückfall und erneutem Wechsel auf Polyphonie kann ein Note-off ohne ID weiterhin der falschen Note zugeordnet werden. Ein weiterer Befund betrifft den Beginn eines Fades beim direkten Aufruf der Engine.

## Nachprüfung der vier Befunde

| Befund | Ergebnis | Beleg |
| --- | --- | --- |
| EL-R13 | Behoben | Der Prozessor erhält −1000 und −1001 als getrennte IDs. Nach Release der ersten C4 blieb in MONO und POLY 2 jeweils eine Taste gehalten, auch mit einem Note-on der Velocity 0. Die Pegel entsprachen dem Kontrolllauf mit IDs 11 und 12 (−18,60 dB und −13,94 dB). Der Adapter-Default und `NoteKey::kNoId` stimmen per `static_assert` überein. `source/processor.cpp:290`, `source/engine_bridge.h:48`, `engine/engine.cpp:211`. |
| EL-R14 | Ursprüngliche Fälle behoben | POLY 2 mit C4/11, C4/12 und G4/13: Nach dem ersten Release ohne ID blieben beide klingenden Tasten gehalten. Erst das zweite C4-Release verringerte die Zahl auf eins. Beim Überlauf des Mono-Stapels blieben nach dem ersten Release 16 Tasten gehalten. Nach dem zweiten waren es 15, und Note 75 übernahm. EL-R17 betrifft eine weitere Folge mit Moduswechsel. `engine/engine.cpp:559`, `engine/engine.cpp:597`. |
| EL-R15 | Ursprüngliche Fälle behoben | Zwei Engines blendeten den gleichen Ton aus. In einer wartete währenddessen Note 91. Nach `AllNotesOff`, erneutem Herunterschalten oder injiziertem Guard betrug die maximale Stereo-Sampledifferenz zur jeweiligen Kontrolle ohne die wartende Taste genau 0. Die Stimme wurde jeweils stillgelegt. EL-R18 betrifft einen Anschlag vor Beginn des Fades. `engine/engine.cpp:691`, `engine/engine.cpp:706`. |
| EL-R16 | Behoben | Im Ablauf 60, 64, ein Quantum Mono, POLY 2, 67, Release 67, Anschlag 69 waren am Ende des Fades zwei Tasten gehalten. Nach dem Release von 69 blieb 60 gehalten. Der Produkttest vergleicht den Anschlag von 69 zusätzlich Sample für Sample mit einer unbenutzten Stimme. `engine/engine.cpp:262`, `tests/test_engine.cpp:1146`. |

Die beiden Textkorrekturen sind vorhanden. Sample-Gleichheit ab SPACE 0,1 setzt dieselbe Hallvorgeschichte voraus. Der Changelog unterscheidet den regulären Betrieb ausdrücklich von Tests mit Fehlerinjektion. `README.md:294`, `CHANGELOG.md:31`.

## Neue Befunde

### EL-R17 · P2 · Nach Mono-Rückfall kann der Release-Fallback eine jüngere, stumme Note vorziehen

**Nachgewiesen, in Engine und Prozessor.** Beim Mono-Rückfall kopiert `NoteOff()` Tonhöhe, Velocity und Schlüssel aus dem letzten gehaltenen Eintrag. Der Anschlagzeitpunkt der Stimme bleibt der des gerade losgelassenen, jüngeren Tons. Zurück in Polyphonie vergleicht der Release-Fallback diesen Zeitpunkt mit den korrekten Anschlagzeiten der verdrängten Tasten. Die ältere klingende Note kann dadurch als die jüngere erscheinen.

Reproduktion:

1. In POLY 2 C4 mit ID 11 anschlagen, dann dieselbe Tonhöhe mit ID 12.
2. Auf MONO wechseln. ID 11 klingt weiter, ID 12 bleibt als verdrängte Taste gespeichert.
3. G4 mit ID 13 anschlagen und explizit loslassen. C4/11 übernimmt wieder.
4. Auf POLY 2 wechseln und C4 ohne ID loslassen. Der erste Release sollte nach der vereinbarten Reihenfolge C4/11 lösen. Tatsächlich verbraucht er den Eintrag von ID 12, und C4/11 klingt bis zum zweiten Release weiter.

Der Engine-Prüfer meldete nach den beiden C4-Releases 1 und 0 gehaltene Tasten. Im Mono-Kontrolllauf waren es 0 und 0. Der Prozessor-Prüfer bestätigte den Unterschied auch im Audio zwischen den beiden Releases (−17,38 dB nach dem Wechsel auf POLY 2, −53,67 dB in der Mono-Kontrolle). Die Folge bleibt innerhalb der vereinbarten Reihenfolge „älteste zuerst“ und benötigt keinen Überlauf.

Kleinste Korrektur: Beim Mono-Rückfall zusammen mit dem Schlüssel auch dessen `stamp` nach `v.stamp` übernehmen. Den kombinierten Wechsel POLY 2 → MONO → POLY 2 mit zwei gleich hohen IDs und anschließendem Release ohne ID in den Test aufnehmen.

Fundstellen `engine/engine.cpp:435`, `engine/engine.cpp:583`, `engine/engine.cpp:609`, `engine/engine.cpp:622`.

### EL-R18 · P3 · Ein vor Render verworfener Anschlag kann den alten Ton beim Fade-Beginn umstimmen

**Nachgewiesen, direkter Engine-Aufruf.** `Render` hält die zuletzt an den Part übergebene Note und Velocity in `dsp_note` und `dsp_velocity`. Beim Beginn eines Fades überschreibt `SetPolyphony()` beide Felder mit dem logischen Schlüssel. Hat seit dem letzten Render ein anderer Anschlag die Stimme übernommen, erhält der ausblendende Part dadurch die Tonhöhe und Velocity des noch nicht gerenderten Anschlags.

Reproduktion bei 48 kHz: 60 und 64 in POLY 2 mit geöffnetem Bow spielen, 60 erneut anschlagen und zwei Quanten rendern. Danach 91 mit Velocity 10 anschlagen. Sie übernimmt den Platz von 64. Noch vor `Render()` auf MONO wechseln. Gegenüber dem identischen Fade ohne Anschlag 91 beträgt die maximale Stereo-Sampledifferenz 0,04625. Die logische Taste 91 wird verworfen. Der Fade des bereits klingenden DSP hat sich trotzdem geändert.

Der aktuelle VST3-Adapter bearbeitet Polyphonie-Steuerpunkte vor den Notenereignissen desselben Quantums. Die geprüfte Aufrufreihenfolge ist am öffentlichen Engine-Einstieg reproduzierbar. Im aktuellen VST3-Pfad wurde sie nicht nachgestellt.

Kleinste Korrektur: Bei bereits gerenderten Stimmen beim Fade-Beginn die letzten `dsp_*`-Werte erhalten. Für einen Part, der noch keinen Klang gerendert hat, kann der vorhandene Fallback für sein Idle-Quantum gelten.

Fundstellen `engine/engine.cpp:278`, `engine/engine.cpp:450`, `engine/engine.cpp:454`, `engine/engine.cpp:681`, `engine/engine.cpp:706`, `adapter/stream_adapter.cpp:174`.

## Weitere Prüfpunkte

- **Verdrängte Tasten.** Gehaltene Tasten werden auf allen vier vorgesehenen Wegen eingetragen: Steal, kleinere Stimmenzahl, Überlauf der Mono-Liste und Auflösen der Mono-Liste beim Wechsel zu Polyphonie. Auf dem letzten Weg behält die klingende Stimme 0 ihren Schlüssel. `FindLost` räumt einen gleichlautenden früheren Eintrag beim Wiederanschlag weg. Der Prüfer bestätigte, dass bei wiederverwendeter ID einmaliges Loslassen ausreicht. Ein falscher nummerierter Release für die verdrängte unnummerierte Note traf nichts. Ein Release ohne ID verbrauchte danach ihren exakten Eintrag, und erst der nächste traf die jüngere nummerierte Note derselben Tonhöhe. Der exakte Treffer hat Vorrang. Der Altersvergleich gilt für den anschließenden Fallback unter nummerierten Treffern. `AllNotesOff`, `Reset` und Guard räumen die Liste auf.
- **Altersvergleich und Mono.** Die Mono-Liste speichert den Zeitpunkt jedes `NoteOn`, behält höchstens 16 Einträge und fällt auf die zuletzt gehaltene Taste zurück. Eine polyphone Stimme aktualisiert ihren `stamp` beim Release für die spätere Zuteilung. In den Altersvergleich für Releases kommen nur Stimmen mit offenem logischem Gate. Der Zeitpunkt einer wartenden Taste ist der ihres Note-on, auch wenn sie erst nach dem Fade hörbar wird. Der Mono-Rückfall ist die in EL-R17 beschriebene Ausnahme.
- **Fade und Stimmenwahl.** Eine wartende Taste verändert während eines bereits laufenden Fades weder DSP-Note noch DSP-Velocity. Coarse, Fine, Bend und die aktuelle Velocity-Skalierung wirken weiter auf den alten Ton. Eine ausblendende Stimme ohne Vormerkung wird vor einer ausblendenden Stimme mit losgelassener Vormerkung gewählt. Beide gehen vor einer gehaltenen Stimme. Beim Ersetzen des losgelassenen Taps ist dessen Release bereits verarbeitet. Der neue Anschlag wartet bis zum Ende des Fades. Bei abgesenkter Stimmenzahl und beim Guard erlöschen die Vormerkungen.
- **Echtzeit.** Die Zusatzliste hat 32 feste Einträge. Suchen und Verschieben sind auf deren Länge begrenzt und liegen auf den Noten- und Stimmenwechselpfaden. Das Ereignislayout des Adapters bleibt bei 12 Byte. Die Release-Tests fanden nach `Prepare()` keine Allokation im getesteten Audio-Pfad.
- **Testabdeckung und Texte.** Die negativen IDs sowie unbekannte und nummernlose Releases sind in `TestNoteKeys` abgedeckt. Im Prozessor testet `TestState` die reservierten IDs in POLY 2. MONO wurde separat geprüft. `TestReleaseOfKeysWithoutVoice` prüft die vier Verlustwege. Sein Überlaufteil verwendet verschiedene Tonhöhen und belegt damit nicht den Fallback bei 33 verdrängten Tasten derselben Tonhöhe. Nach Verdrängen eines Listeneintrags kann ein Release ohne ID auch den nächsten noch gespeicherten verdrängten Eintrag treffen. Die Aussage im CHANGELOG, es ende dann die älteste *klingende* Note, ist dafür zu eng. `TestVoiceWantedWhileFading` prüft das Ersetzen des wartenden Taps und die Gleichheit des Fades in drei Abbruchvarianten. Der direkte Aufruf aus EL-R18 und der kombinierte Moduswechsel aus EL-R17 fehlen. Produkt und Engine sind 0.2.2, der Adapter 0.1.1. README und CHANGELOG beschreiben die übrigen vorgesehenen Abläufe passend.

## Build und Sample-Vergleich

Eigener Release-x64-Build mit Visual Studio 2026 Build Tools, MSVC 19.51 und SDK `9fad977`. Zu Beginn lag der Produktstand als Arbeitskopie vor. Während der Prüfung wurde er als `0f735ee` committet. `f8e6861` ergänzt die Prüfunterlagen. Der Steinberg-Validator meldete **47 bestanden, 0 fehlgeschlagen**. CTest bestand **4 von 4** in 192,72 s (`elements.dsp`, `elements.engine`, `elements.plugin`, `elements.provenance`). Die Provenienzprüfung erfasste 47 unveränderte und 16 angepasste Upstream-Dateien.

Die Engine aus `07959fe` (0.2.0) und aus `f3c0fe6` (0.2.1) wurde jeweils gegen denselben unveränderten DSP-Kern gebaut. Je 18 Läufe von sechs Sekunden bei 32, 48 und 96 kHz ergaben in allen drei Ständen identische Stereo-Hashes. Pro Rate wurden 1, 2, 4, 8 und 16 Stimmen sowie Wechsel im Abstand von mindestens 61 Quanten geprüft. Die Eingabe enthielt einen Kanal ohne IDs, wiederholte Tasten, Regler, Pitch Bend und `AllNotesOff`. Nummerierte Tasten und Wechsel mitten im Fade waren aus diesem Kompatibilitätsvergleich ausgenommen und wurden in den gezielten Prüffällen untersucht.

Debug, natives Fenster, DAW und Hörtests waren nicht Teil dieses Laufs.
