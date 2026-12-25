# Umsetzung der Nachprüfung von 0.2.1

* **Stand:** 2026-12-25
* **Bericht:** [CODEX_REVIEW_0.2.1_NACHPRUEFUNG.md](CODEX_REVIEW_0.2.1_NACHPRUEFUNG.md)
  (EL-R13 bis EL-R16), geprüft auf `elements-0.1.5` @ `f3c0fe6`
* **Umgesetzt in:** Mendelejew 0.2.2
* **Umgesetzt von:** Claude (Fable 5.2)

Alle vier neuen Befunde sind am Code nachvollzogen, bestätigt und behoben.
Dazu sind die zwei Textstellen berichtigt, die der Bericht unter EL-R08 und
unter „Tests und Dokumentation" nennt. Kern (`core/`), Adapter, Parameter
und Zustände sind unverändert.

## EL-R13 (P2) — Reservierte negative Noten-IDs fallen auf dieselbe Taste

**Bestätigt:** ja. Der Prozessor machte aus jeder negativen Nummer −1, und
die Engine las jedes negative Vorzeichen als „keine Nummer". VST3 kennt nur
−1 als „keine" und hält −10000 bis −1000 für Nummern frei, die ein Plugin
selbst vergibt.

**Umsetzung:** Nur −1 heißt „keine Nummer" (`NoteKey::kNoId`). Jede andere
Nummer ist eine Nummer.

* `Processor::ReadEvents` reicht `noteId` unverändert weiter.
* `Impl::SameKey` vergleicht die Nummern direkt; „keine" ist ein Wert wie
  jeder andere. `Impl::NumberedKey` fragt nach `kNoId` statt nach dem
  Vorzeichen.
* `engine_bridge.h` hält per `static_assert` fest, dass ein Event ohne
  Nummer `kNoId` trägt.

**Tests:** `TestNoteKeys` (Engine, mit 1 und 2 Stimmen): zwei gleich hohe
Noten mit −1000 und −1001, einzeln losgelassen; ein Note-off mit −2 trifft
nichts; ein Note-off ohne Nummer findet auch eine Note mit negativer Nummer.
In `TestState` der Block „Two notes of one pitch from the host": derselbe
Ablauf durch den Prozessor, einmal mit Note-off, einmal mit Note-on der
Velocity 0.

## EL-R14 (P2) — Ein später Note-off ohne ID löst die gleich hohe Ersatznote

**Bestätigt:** ja. Die Engine vergaß eine Taste, sobald sie ihre Stimme
verlor. Kam ihr Note-off ohne Nummer, fand die Rückfallregel („die älteste
Note mit Nummer auf Kanal und Tonhöhe") nur noch die Note, die weiter klang,
und ließ sie los. Die Regel habe ich in 0.2.1 selbst eingeführt.

**Umsetzung:** Eine Taste, die ihre Stimme verliert, während sie gedrückt
ist, kommt in eine Liste (`Impl::lost`, 32 Plätze, `Engine::kLostKeys`). Sie
bleibt stumm wie bisher. Gemerkt wird nur ihr Loslassen:

* Ein Note-off, das genau diese Taste meint (Nummer, Kanal, Tonhöhe), nimmt
  sie aus der Liste und lässt sonst nichts los.
* Ein Note-off ohne Nummer gilt der **ältesten** Note mit Nummer auf Kanal
  und Tonhöhe, gleich ob sie klingt oder in der Liste steht. Verglichen wird
  der Zeitpunkt des Anschlags. Steht die älteste in der Liste, wird nur ihr
  Eintrag verbraucht.
* Wird dieselbe Taste neu angeschlagen, ist ihr alter Eintrag erledigt.
* `AllNotesOff`, `Reset` und der Guard leeren die Liste.

Eine Taste verliert ihre Stimme auf vier Wegen, und alle vier tragen sie
ein: Eine andere Taste nimmt die Stimme (`NoteOn`); die Stimme fällt mit
einer kleineren Stimmenzahl weg (`SetPolyphony`); mit einer Stimme ist sie
die siebzehnte gehaltene und fällt aus der Liste der gehaltenen Tasten
(`NoteOn`); beim Wechsel von einer auf mehrere Stimmen stand sie in dieser
Liste, ohne zu klingen (`SetPolyphony`). Damit die Reihenfolge auch mit
einer Stimme stimmt, trägt jeder Eintrag der Liste der gehaltenen Tasten
jetzt den Zeitpunkt seines Anschlags.

**Rückfallregel bei Überlauf:** Sind 32 solche Tasten gemerkt, fällt die am
längsten gemerkte heraus. Ein Note-off ohne Nummer, das ihr galt, lässt dann
wie in 0.2.1 die älteste klingende Note dieser Tonhöhe los. Dafür müssen 32
Tasten gleichzeitig ohne Stimme gedrückt sein.

**Was mehrdeutig bleibt:** Ohne Nummern im Note-off ist die Zuordnung eine
Annahme („die ältere zuerst"). Lässt der Host zwei gleich hohe Noten in
vertauschter Reihenfolge los, endet die falsche. Das lässt sich ohne Nummern
nicht entscheiden; der Bericht sagt dasselbe.

**Unverändert:** Ein Host ohne Nummern hat je Kanal und Tonhöhe nur eine
Taste. Für ihn ändert die Liste nichts am Klang (siehe Vergleich unten).

**Tests:** `TestReleaseOfKeysWithoutVoice` (Engine): der Ablauf des Berichts
(C4 mit 11, C4 mit 12, G4 mit 13 in POLY 2), das Note-off der verdrängten
Note einmal ohne und einmal mit Nummer; mit einer Stimme die siebzehnte
Taste; eine Stimme, die mit kleinerer Stimmenzahl wegfällt; der Wechsel von
einer auf zwei Stimmen; mehr solche Tasten, als gemerkt werden.

## EL-R15 (P3) — Das Verwerfen einer wartenden Taste verändert den alten Fade

**Bestätigt:** ja. `Strike` schrieb Note und Velocity der wartenden Taste in
die Stimme, und `Render` hielt Tonhöhe und Stärke nur fest, solange
`strike_pending` stand. Wurde die Taste verworfen, rechnete der Rest der
Ausblendung mit ihrer Tonhöhe und Velocity.

**Umsetzung:** Die Stimme führt getrennt, was ihr DSP spielt: `dsp_note` und
`dsp_velocity`. Außerhalb einer Ausblendung folgen sie der Taste. Beginnt
eine Ausblendung, bleiben sie beim ausblendenden Ton stehen, bis sie vorbei
ist. Die wartende Taste steht nur in `note`, `velocity` und `key` und kommt
erst an den DSP, wenn er nach der Ausblendung neu startet. Ob die Taste
wartet, losgelassen oder verworfen wird, ändert an der Ausblendung nichts.

Nebenbei folgt der ausblendende Ton damit auch während des Wartens wieder
den Stimmreglern. In 0.2.1 standen Tonhöhe und Stärke in dieser Zeit still.

**Tests:** `TestVoiceWantedWhileFading`, dritter Teil: zwei Engines blenden
dieselbe Stimme aus, eine mit wartender Taste (Note 91, Velocity 127), eine
ohne. Die Taste wird auf drei Wegen verworfen: `AllNotesOff`, erneutes
Herunterschalten, Guard. Beide Ausgänge sind jeweils Sample für Sample
gleich.

## EL-R16 (P3) — Eine losgelassene wartende Taste belegt den einzigen freien Platz

**Bestätigt:** ja. Eine ausblendende Stimme mit wartender Taste galt als
belegt, auch wenn die Taste schon wieder oben war. Die nächste Taste stahl
deshalb eine gehaltene Stimme.

**Umsetzung:** `ChooseVoice` hat einen weiteren Schritt vor dem Stehlen:
eine ausblendende Stimme, deren wartende Taste schon losgelassen ist, und
zwar die am längsten losgelassene. Die neue Taste tritt an die Stelle der
alten; deren kurzer Anschlag entfällt. Kommt keine neue Taste, schlägt die
losgelassene wie bisher für ein Quantum an.

Die Reihenfolge ist damit: die Stimme derselben Taste; eine freie derselben
Tonhöhe; die am längsten losgelassene freie; eine ausblendende ohne wartende
Taste; eine ausblendende, deren wartende Taste oben ist; sonst weicht die am
längsten angeschlagene.

**Tests:** `TestVoiceWantedWhileFading`, erster Teil, dritter Durchgang: der
Ablauf des Berichts (60, 64, Mono, POLY 2, 67, loslassen, 69). Taste 60
bleibt gehalten, und 69 klingt Sample für Sample wie auf einer Stimme aus der
Ruhe.

## Berichtigte Texte

* **EL-R08.** README („Known differences") und CHANGELOG sagen jetzt, dass
  Töne bei SPACE ab 0,1 nur dann Sample für Sample wie in 0.1.4 klingen, wenn
  der Hall vorher dasselbe gehört hat. Ein Ton, der über 0,1 angeschlagen
  wird, während eine abweichende Fahne noch klingt, ist mit ihr zusammen zu
  hören.
* **Guard.** Der CHANGELOG-Satz lautet jetzt: Der Guard hat in keinem Test
  und keiner Messung eingegriffen, in der der Fehler nicht eigens eingespeist
  war.

## Zu den weiteren Prüfpunkten des Berichts

* **Stimme 0 nach einem Guard-Neustart** bekommt weiterhin kein eigenes
  Leerlauf-Quantum. Der Bericht legt keine Änderung fest; ich habe nichts
  geändert.
* **Speicher der Events** (58 KiB mehr je Instanz seit 0.2.1): unverändert.
  Die Liste der Tasten ohne Stimme kostet 32 Einträge zu 24 Byte in der
  Engine, fest angelegt.

## Was sonst geändert ist

* Version 0.2.2; Engine 0.2.2; Adapter weiter 0.1.1.
* README (Status, MIDI, „What a key is", „Changing the number", Known
  differences, Tests), CHANGELOG, DAW-Prüfliste (Nr. P16),
  `docs/PLANUNG.md`, `tools/stage_result.ps1`.

## Gegenprobe der Tests

Die neuen Engine-Tests liefen einmal gegen das alte Verhalten: eine Kopie
von `engine.cpp` außerhalb des Repos, in der sich jede der vier Korrekturen
einzeln per Schalter zurücknehmen lässt. Ohne Schalter bestehen alle. Mit
jedem Schalter schlägt der zugehörige Test fehl:

| Zurückgenommen | Fehlgeschlagen |
| --- | --- |
| EL-R13 | `TestNoteKeys` (zwei Noten mit −1000 und −1001 sind eine Taste) |
| EL-R14 | `TestReleaseOfKeysWithoutVoice` (das Note-off der verdrängten Note löst die klingende) |
| EL-R15 | `TestVoiceWantedWhileFading`, dritter Teil (die Ausblendung weicht ab) |
| EL-R16 | `TestVoiceWantedWhileFading`, dritter Durchgang (Taste 60 verliert ihre Stimme) |

Die Prozessor-Hälfte von EL-R13 ist ebenso gegengeprüft: Mit der alten
Zeile in `Processor::ReadEvents` (negative Nummern zu −1) schlägt
`elements.plugin` im Block „Two notes of one pitch from the host" fehl. Die
Zeile ist danach wiederhergestellt. Der erste Release-Lauf danach schlug an
derselben Stelle fehl: Die wiederhergestellte Datei trug ihren alten
Zeitstempel, und der Build hatte sie nicht neu übersetzt. Nach erzwungener
Neuübersetzung bestehen alle Tests; die Ergebnisse unten sind die dieses
Laufs.

## Vergleich mit 0.2.0 und 0.2.1

Das Vergleichsprogramm aus 0.2.1 (nicht Teil des Repos) spielte dieselbe
Zufallseingabe durch die Engines von `07959fe` (0.2.0), `f3c0fe6` (0.2.1)
und 0.2.2: Noten ohne Nummer auf einem Kanal, auch wiederholte Tasten,
Regler, Pitch-Rad, `AllNotesOff`. 21 Läufe von je 30 s mit 1, 2, 4, 8 und 16
Stimmen und mit wechselnder Stimmenzahl (frühestens alle 20 Quanten, also
nie innerhalb einer Ausblendung). **Kein Sample weicht ab**, weder von 0.2.0
noch von 0.2.1.

Der Vergleich deckt die Wege nicht ab, die 0.2.2 ändert: Noten mit Nummern,
mehrere Kanäle und Tasten auf ausblendenden Stimmen. Dort soll 0.2.2 anders
klingen als 0.2.1.

## Ergebnisse

Build mit Visual Studio 2026 Build Tools, Worktree `.work/elements-0.1.5/wt`
auf `0fa231b` plus die Änderungen, die danach als `0f735ee` committet wurden.

| | Release | Debug |
| --- | --- | --- |
| Build | ohne Fehler, keine Warnung im eigenen Code | ohne Fehler, keine Warnung im eigenen Code |
| Steinberg-Validator | 47 bestanden, 0 fehlgeschlagen | 47 bestanden, 0 fehlgeschlagen |
| `elements.dsp` | bestanden | bestanden |
| `elements.engine` | bestanden | bestanden |
| `elements.plugin` | bestanden | bestanden |
| `elements.provenance` | bestanden | bestanden |

Last im Release-Lauf unverändert: 3,2 % eines Kerns bei 1, 26 % bei 8 und
52 % bei 16 klingenden Stimmen (48 kHz, alle drei Anreger).

Nicht geprüft: Fenster, DAW, Gehör.
