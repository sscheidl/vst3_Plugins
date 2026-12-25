# Umsetzung der zweiten Nachprüfung (0.2.2)

* **Stand:** 2026-12-25
* **Bericht:** [CODEX_REVIEW_0.2.2_NACHPRUEFUNG.md](CODEX_REVIEW_0.2.2_NACHPRUEFUNG.md)
  (EL-R17, EL-R18), geprüft auf `elements-0.1.5` @ `0f735ee`
* **Umgesetzt in:** Mendelejew 0.2.3
* **Umgesetzt von:** Claude (Fable 5.2)

Beide Befunde sind am Code nachvollzogen, bestätigt und behoben. Dazu sind
die Textstelle und die Testlücke bereinigt, die der Bericht unter
„Testabdeckung und Texte" nennt. Kern (`core/`), Adapter, Prozessor,
Parameter und Zustände sind unverändert; geändert ist nur die Engine.

## EL-R17 (P2) — Nach Mono-Rückfall zieht der Release-Fallback eine jüngere, stumme Note vor

**Bestätigt:** ja. Übernimmt mit einer Stimme die zuletzt gehaltene Taste
wieder den Ton, kopierte `NoteOff()` Tonhöhe, Velocity und Schlüssel in die
Stimme, den Anschlagzeitpunkt aber nicht. Die Stimme trug den Zeitpunkt der
gerade losgelassenen, jüngeren Taste. Der Vergleich „älteste zuerst" für ein
Note-off ohne Nummer hielt die klingende Note deshalb für jünger als eine
stumme Taste derselben Tonhöhe.

**Umsetzung:** Der Rückfall übernimmt mit dem Schlüssel auch dessen `stamp`
in die Stimme. Damit gilt ohne Ausnahme, was der Altersvergleich
voraussetzt: Der Zeitpunkt einer Stimme mit offenem Gate ist der Anschlag
ihrer Taste.

Die anderen Stellen, an denen eine Stimme ihren Schlüssel bekommt, habe ich
daraufhin durchgesehen: `Strike` setzt Schlüssel und Zeitpunkt zusammen;
`SetPolyphony` übernimmt beim Wechsel auf eine Stimme den Zeitpunkt der
ersten Stimme in die Liste der gehaltenen Tasten und lässt ihn beim Wechsel
zurück in der Stimme stehen. Der Rückfall war die einzige Stelle, die den
Schlüssel ohne den Zeitpunkt setzte.

**Tests:** `TestReleaseOfKeysWithoutVoice` (Engine): der Ablauf des Berichts
(C4/11, C4/12 in POLY 2, MONO, G4/13 an und aus, POLY 2, zwei Note-offs ohne
Nummer), einmal mit dem Wechsel zurück und einmal durchgehend mit einer
Stimme. In `TestState` derselbe Ablauf durch den Prozessor: Nach dem ersten
Note-off ohne Nummer ist keine Taste mehr gehalten.

## EL-R18 (P3) — Ein vor Render verworfener Anschlag stimmt den alten Ton beim Fade-Beginn um

**Bestätigt:** ja. Beim Beginn einer Ausblendung setzte `SetPolyphony()`
`dsp_note` und `dsp_velocity` auf die Taste der Stimme. Hatte seit dem
letzten Quantum eine andere Taste die Stimme übernommen, war das die Taste,
die nie zu hören war. Ich hatte die Zeile in 0.2.2 so gesetzt, damit dieser
Fall wie in 0.2.0 klingt; dort stimmte er den Ton ebenfalls um.

**Umsetzung:** Eine Stimme, die schon gerendert wurde, behält beim Beginn der
Ausblendung, was ihr DSP zuletzt gespielt hat. Nur eine Stimme, die noch nie
gerendert wurde, nimmt die Note ihrer Taste für ihr Leerlauf-Quantum; sie hat
nichts gespielt, das sich umstimmen ließe.

**Folge:** In diesem einen Fall klingt 0.2.3 anders als 0.2.0 bis 0.2.2: eine
Taste übernimmt eine klingende Stimme, und im selben halben Millisekunden-Takt
fällt die Stimme weg. Der ausblendende Ton behält jetzt seine Tonhöhe. Über
VST3 kommt die Reihenfolge nicht vor, weil der Adapter den Wechsel der
Stimmenzahl vor den Noten desselben Quantums ausführt; das hält auch der
Bericht fest.

**Tests:** `TestVoiceWantedWhileFading`, letzter Teil: der Ablauf des
Berichts (60 und 64 gestrichen, 60 erneut, 91 mit Velocity 10 nimmt die
Stimme von 64, vor dem nächsten Quantum auf eine Stimme). Verglichen wird
Sample für Sample mit demselben Ablauf ohne die Taste 91.

## Text und Testlücke

* **Überlauf der gemerkten Tasten.** CHANGELOG, README und `engine.h` sagen
  jetzt, was geschieht: Fällt die am längsten gemerkte Taste heraus, gilt ein
  Note-off ohne Nummer, das ihr galt, der nächstältesten Taste ihrer
  Tonhöhe, stumm oder klingend. Eine Note dieser Tonhöhe kann dann ein
  Loslassen zu früh enden. 0.2.2 schrieb „die älteste klingende".
* **Test dazu.** `TestReleaseOfKeysWithoutVoice` hat einen Teil mit 36 Tasten
  **derselben** Tonhöhe in POLY 2: 34 verlieren ihre Stimme, 2 davon fallen
  aus der Liste. 32 Note-offs ohne Nummer verbrauchen die gemerkten Einträge,
  das 33. und 34. lösen die beiden klingenden Noten, die letzten zwei treffen
  nichts. Nichts bleibt hängen.

## Was sonst geändert ist

* Version 0.2.3; Engine 0.2.3; Adapter weiter 0.1.1.
* README (Status, „What a key is", „Changing the number", Tests), CHANGELOG,
  DAW-Prüfliste (nur Kopf; kein neuer Schritt), `docs/PLANUNG.md`,
  `tools/stage_result.ps1`.

## Gegenprobe der Tests

Die neuen Engine-Tests liefen einmal gegen das alte Verhalten: eine Kopie
von `engine.cpp` außerhalb des Repos, in der sich jede der beiden Korrekturen
einzeln per Schalter zurücknehmen lässt. Ohne Schalter bestehen alle.

| Zurückgenommen | Fehlgeschlagen |
| --- | --- |
| EL-R17 | `TestReleaseOfKeysWithoutVoice`, Durchgang mit dem Wechsel zurück (nach dem ersten Note-off ist noch eine Taste gehalten) |
| EL-R18 | `TestVoiceWantedWhileFading`, letzter Teil (größte Abweichung zur Ausblendung ohne die Taste: 0,0437) |

Der Prozessor-Test zu EL-R17 ist ebenso gegengeprüft, im Debug-Build: Ohne
die Zeile, die den Zeitpunkt übernimmt, schlägt `elements.plugin` im Block
„Two notes of one pitch from the host" fehl. Die Datei ist danach Byte für
Byte wiederhergestellt, neu übersetzt, und der Test besteht wieder. Der
Release-Build, aus dem das bereitgestellte Plugin stammt, war davon nicht
berührt.

## Vergleich mit 0.2.0 bis 0.2.2

Das Vergleichsprogramm (nicht Teil des Repos) spielte dieselbe
Zufallseingabe durch die Engines von `07959fe` (0.2.0), `f3c0fe6` (0.2.1),
`0f735ee` (0.2.2) und 0.2.3: Noten ohne Nummer auf einem Kanal, auch
wiederholte Tasten, Regler, Pitch-Rad, `AllNotesOff`, ein Ereignis je
Quantum. 21 Läufe von je 30 s mit 1, 2, 4, 8 und 16 Stimmen und mit
wechselnder Stimmenzahl (frühestens alle 20 Quanten). **Kein Sample weicht
ab**, von keiner der drei Fassungen.

Der Vergleich deckt weder Noten mit Nummern noch den Fall aus EL-R18 ab
(Anschlag und Wegfall der Stimme im selben Quantum); dort soll 0.2.3 anders
klingen.

## Ergebnisse

Build mit Visual Studio 2026 Build Tools, Worktree `.work/elements-0.1.5/wt`
auf `f8e6861` plus die Änderungen, die danach als `72b55fc` committet wurden.

| | Release | Debug |
| --- | --- | --- |
| Build | ohne Fehler, keine Warnung im eigenen Code | ohne Fehler, keine Warnung im eigenen Code |
| Steinberg-Validator | 47 bestanden, 0 fehlgeschlagen | 47 bestanden, 0 fehlgeschlagen |
| `elements.dsp` | bestanden | bestanden |
| `elements.engine` | bestanden | bestanden |
| `elements.plugin` | bestanden | bestanden |
| `elements.provenance` | bestanden | bestanden |

Last im Release-Lauf im Rahmen der Messstreuung unverändert: 3,3 % eines
Kerns bei 1, 26 % bei 8 und 53 % bei 16 klingenden Stimmen (48 kHz, alle drei
Anreger).

Nicht geprüft: Fenster, DAW, Gehör.
