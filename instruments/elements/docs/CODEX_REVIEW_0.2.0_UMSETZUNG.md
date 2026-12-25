# Umsetzung der Prüfungen von 0.1.5 und 0.2.0

* **Stand:** 2026-12-25
* **Berichte:** [CODEX_REVIEW_0.1.5.md](CODEX_REVIEW_0.1.5.md) (EL-R07,
  EL-R08) und [CODEX_REVIEW_0.2.0.md](CODEX_REVIEW_0.2.0.md) (EL-R09 bis
  EL-R12), geprüft auf `elements-0.1.5` @ `07959fe`
* **Umgesetzt in:** Mendelejew 0.2.1
* **Umgesetzt von:** Claude (Fable 5.2)

Alle sechs Befunde sind am Code nachvollzogen und bestätigt. Fünf sind im
Code behoben, EL-R08 ist eine Eigenschaft der Korrektur von 0.1.5 und jetzt
beschrieben. Kern (`core/`), Parameter und Zustände sind unverändert.

## EL-R09 (P2) — Ein Note-off beendet eine andere Note gleicher Tonhöhe

**Bestätigt:** ja. Prozessor, Adapter-Event und Engine kannten von einer
Note nur die Tonhöhe. Zwei Note-ons gleicher Tonhöhe waren dieselbe Taste,
mit einer Stimme wie mit mehreren.

**Umsetzung:** Eine Note trägt jetzt ihre Taste mit: `NoteKey` in
`engine/engine.h`, bestehend aus der Notennummer des Hosts (`noteId`,
negativ für „keine") und dem Kanal. **Nummer, Kanal und Tonhöhe zusammen**
sind die Taste (`Impl::SameKey`).

* `Processor::ReadEvents` liest `noteId` und `channel` aus Note-on und
  Note-off. Negative Nummern werden zu −1, Kanäle außerhalb 0..15 zu 0.
* `EngineEvent` (Adapter 0.1.1) hat dafür die Felder `id` und `channel`;
  `data` ist jetzt ein Byte. `EngineBridge` reicht beides an
  `Engine::NoteOn` und `Engine::NoteOff` weiter.
* Die Bildschirmklaviatur spielt auf einem eigenen Kanal jenseits der 16
  MIDI-Kanäle (`Processor::kScreenChannel`). Eine Bildschirmtaste und
  dieselbe Note vom Host sind damit zwei Tasten.
* **Mit einer Stimme** führt die Liste der gehaltenen Tasten die Taste
  statt der Tonhöhe. Das Loslassen der ersten von zwei gleich hohen Noten
  nimmt nur sie aus der Liste; die zweite klingt weiter.
* **Mit mehreren Stimmen** wählt `ChooseVoice` in dieser Reihenfolge: die
  Stimme derselben Taste; sonst eine freie, die zuletzt diese Tonhöhe
  spielte; sonst die am längsten losgelassene; sonst die noch ausblendende
  (EL-R10); sonst weicht die am längsten angeschlagene. Zwei gleich hohe
  Noten mit verschiedener Nummer oder verschiedenem Kanal bekommen also je
  eine Stimme, solange beide gehalten sind.

**Warum Nummer und Tonhöhe und nicht die Nummer allein:** VST3 verlangt −1
für „keine Nummer". Ein Host, der das Feld stattdessen bei jeder Note auf 0
lässt, hätte mit der Nummer allein nur noch eine Taste. So verhält er sich
wie ein Host ohne Nummern.

**Warum Schritt zwei in der Stimmenwahl:** Ein Host, der jede Note neu
nummeriert, trifft Schritt eins nie. Ohne Schritt zwei schlüge eine
wiederholte Taste dort jedes Mal eine andere Stimme an und klänge anders als
in einem Host ohne Nummern. Mit ihm trifft sie denselben Resonator wie
bisher.

**Note-off ohne Nummer für eine Note mit Nummer:** Es lässt die älteste
solche Note auf Kanal und Tonhöhe los, damit nichts hängt. Den umgekehrten
Fall (Nummer nur im Note-off) behandle ich nicht; er führt zu keinem
Treffer.

**Unverändert:** Noten verschiedener Tonhöhe und eine doppelt angeschlagene
Taste in einem Host ohne Nummern spielen wie in 0.2.0.

**Tests:** `TestNoteKeys` (Engine: Nummern, Kanäle, Note-off ohne Nummer,
je mit 1 und 2 Stimmen; Wiederanschlag auf derselben Stimme) und in
`TestState` der Block „Two notes of one pitch from the host": der Ablauf aus
dem Bericht durch den Prozessor, dazu Kanäle, ein Host mit Nummer 0 für
alles und ein Kanal außerhalb 0..15.

## EL-R10 (P3) — Schnelles Ab- und Aufschalten stiehlt eine erhaltene Stimme

**Bestätigt:** ja. Eine Stimme, die nach dem Hochschalten wieder dazugehört,
war bis zum Ende ihrer Ausblendung von der Wahl ausgeschlossen. Eine neue
Taste nahm deshalb einer gehaltenen die Stimme.

**Umsetzung:** `ChooseVoice` nimmt eine noch ausblendende Stimme, bevor es
eine gehaltene stiehlt, und zwar die mit dem kürzesten Rest. Die Taste
**wartet** auf ihr: Die Stimme blendet unverändert zu Ende (Gate
geschlossen, Tonhöhe und Stärke des alten Tons), danach startet ihr DSP neu
und schlägt die Taste an, wie jede Stimme aus der Ruhe. Der Ton kommt damit
höchstens 4 ms später. Wird die Taste während des Wartens losgelassen,
schlägt sie trotzdem für ein Quantum an, wie sonst auch. Wird die
Stimmenzahl währenddessen wieder verringert, ist die wartende Taste
vergessen.

Die Ausblendung abzubrechen kam nicht in Frage: Der Pegel spränge von der
Rampe zurück auf eins.

**Nicht geändert:** Tasten, die auf den weggefallenen Stimmen gehalten
waren, bleiben vergessen und werden der frei gewordenen Stimme nicht wieder
zugeteilt. Das ist seit 0.2.0 so beschrieben („their keys are forgotten")
und steht jetzt auch im README. Im Ablauf des Berichts bleibt Taste 60 nach
der Korrektur gehalten; Taste 64 muss neu angeschlagen werden.

**Tests:** `TestVoiceWantedWhileFading`: der Ablauf des Berichts. Die Engine
wird Sample für Sample mit einer zweiten verglichen, deren zweite Stimme nie
gespielt hat und die die Taste genau am Ende der Ausblendung bekommt. Dazu:
Taste während des Wartens losgelassen; Stimmenzahl während des Wartens
verringert.

## EL-R11 (P3) — Nach dem Guard fällt der nächste Anschlag einer gesunden Stimme aus

**Bestätigt:** ja. Der Guard setzte `last_gate` aller Stimmen auf falsch,
obwohl die gesunden DSP-Stimmen ihr Gate in diesem Quantum offen gesehen
hatten. `Strike()` ließ deshalb das Schließquantum aus.

**Umsetzung:** `last_gate` wird nur noch für die Stimme zurückgesetzt, deren
DSP der Guard neu startet. Die anderen behalten, was ihr DSP gesehen hat.
`Engine::Gate()` (nur für Tests und Diagnose) meldet deshalb im
Fehlerquantum noch ein offenes Gate und im nächsten ein geschlossenes; der
vorhandene Test ist entsprechend angepasst.

## EL-R12 (P3) — Guard-Reset von Stimme 0 gibt den anderen den Default-Patch

**Bestätigt:** ja. `Render()` hielt eine Referenz auf den Patch von
Stimme 0, den `StartDsp(0)` in derselben Schleife neu initialisiert.

**Umsetzung:** `Render()` nimmt nach `UpdatePatch()` eine Kopie des Patches;
sie gilt für das ganze Quantum.

**Test zu EL-R11 und EL-R12:** `TestGuardLeavesOtherVoices`. Zwei Engines
mit zwei Stimmen spielen dasselbe, die erste Stimme stumm (angeschlagen,
während kein Anreger offen war), die zweite klingend, Regler weit weg von
den DSP-Vorgaben, Hall offen. Eine bekommt den Fehler auf Stimme 0, die
andere stattdessen `AllNotesOff()`. Danach wird die zweite Stimme sofort
wieder angeschlagen. Beide Ausgänge sind Sample für Sample gleich.

## EL-R07 (P3) — Kleine Griffbewegungen skalieren das native Fenster

**Bestätigt:** am Code, nicht am Fenster gemessen. Rundet der neue Zoom auf
die Größe, die das Fenster schon hat, ging er ohne Anfrage an den Host
direkt in `CFrame::setZoom()`.

**Umsetzung:** `Editor::GripDragged` rechnet die Größe zum neuen Zoom aus
und tut nichts, wenn sie der jetzigen (`rect`) gleicht. Der Zoom bleibt
dann, wie er ist; die Maus bestimmt ihn ohnehin aus ihrer absoluten
Position neu, sobald ein Pixel dazukommt.

**Kein automatischer Test:** Die Fenstertests laufen ohne natives Fenster.
Zu prüfen in der Nachprüfung mit dem Messaufbau des Berichts und in der DAW
(Prüfliste Nr. 4b).

## EL-R08 (P3) — Wechsel von trocken auf Hall klingt anders als in 0.1.4

**Bestätigt:** ja, und nicht zu beheben, ohne die Korrektur von 0.1.5
aufzugeben: Der Hall hört unter SPACE 0,1 weiter zu, und er hört jetzt das
mittige Signal. Wer dort spielt und SPACE dann aufdreht, bekommt eine andere
Hallfahne als in 0.1.4, auf beiden Kanälen.

**Umsetzung:** Beschrieben im README („Known differences", SPACE below 0.1)
und im CHANGELOG unter 0.2.1. Die Aussage „ab 0,1 Sample für Sample gleich"
gilt für Töne, die bei SPACE ab 0,1 gespielt werden.

## Was sonst geändert ist

* Version 0.2.1; Engine 0.2.1; Adapter 0.1.1.
* README (Status, MIDI, Polyphonie, Known differences, Tests), CHANGELOG,
  DAW-Prüfliste (Nr. 4b, P13 bis P15), `docs/PLANUNG.md`,
  `tools/stage_result.ps1`.

## Gegenprobe der Tests

Jeder neue Engine-Test wurde einmal gegen das alte Verhalten gebaut (die
jeweilige Korrektur per Schalter zurückgenommen, die Schalter danach wieder
entfernt). Alle vier schlugen fehl: `TestNoteKeys` ohne EL-R09,
`TestVoiceWantedWhileFading` ohne EL-R10, `TestGuardLeavesOtherVoices` ohne
EL-R11 und ohne EL-R12.

## Vergleich mit 0.2.0

Ein eigenes Vergleichsprogramm (nicht Teil des Repos) spielte dieselbe
Zufallseingabe durch die Engine von `07959fe` und die von 0.2.1: Noten ohne
Nummer auf einem Kanal, auch wiederholte Tasten, Regler, Pitch-Rad,
`AllNotesOff`. 21 Läufe von je 30 s mit 1, 2, 4, 8 und 16 Stimmen und mit
wechselnder Stimmenzahl (frühestens alle 20 Quanten, also nie innerhalb
einer Ausblendung). **Kein Sample weicht ab.**

Der erste Lauf fand dabei einen Fehler in meiner Umsetzung: Ausblendende
Stimmen folgten der gleitenden Feinstimmung nicht mehr. Tonhöhe und Stärke
bleiben jetzt nur stehen, solange auf der Stimme eine Taste wartet.

## Ergebnisse

Build mit Visual Studio 2026 Build Tools, Worktree `.work/elements-0.1.5/wt`
auf `07959fe` plus die Änderungen, die danach als `f3c0fe6` committet wurden.

| | Release | Debug |
| --- | --- | --- |
| Build | ohne Fehler, keine Warnung im eigenen Code | ohne Fehler |
| Steinberg-Validator | 47 bestanden, 0 fehlgeschlagen | 47 bestanden, 0 fehlgeschlagen |
| `elements.dsp` | bestanden | bestanden |
| `elements.engine` | bestanden | bestanden |
| `elements.plugin` | bestanden | bestanden |
| `elements.provenance` | bestanden | bestanden |

Last im Release-Lauf unverändert: 3,2 % eines Kerns bei 1, 26 % bei 8 und
52 % bei 16 klingenden Stimmen (48 kHz, alle drei Anreger).

Nicht geprüft: Fenster, DAW, Gehör. EL-R07 hat keinen automatischen Test.
