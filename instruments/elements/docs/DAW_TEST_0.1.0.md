# DAW-Prüfliste: Mendelejew 0.1.5 (Projekt Elements)

Gilt für 0.1.5: Korrekturen aus dem Codex-Review und seinen Nachprüfungen
(0.1.2), Reglerfarben (0.1.3), Oktavtasten, Damping-Richtung und Navigation
(0.1.4), Stereobild bei kleinem Space, Tooltips gesperrter Tasten und
Griff-Feld (0.1.5); der Dateiname bleibt der der ersten Fassung.

Was automatisch nicht prüfbar ist und in der DAW (Studio One) noch aussteht.
Ergebnisse bitte hier eintragen: PASS, FAIL mit kurzer Beschreibung, oder
offen.

Installation: den Ordner `Mendelejew.vst3` aus
`build\windows-vs2026-x64\VST3\Release\` nach
`C:\Program Files\Common Files\VST3\` kopieren (braucht Adminrechte), DAW neu
scannen lassen. Eine Kopie unter dem Arbeitstitel (`Elements.vst3`) oder eine
zweite im Benutzer-Ordner `%LOCALAPPDATA%\Programs\Common\VST3\` vorher
entfernen: Alle haben dieselben Klassen-IDs.

## Laden und Spielen

| Nr. | Prüfung | Ergebnis |
| --- | --- | --- |
| 1 | Plugin erscheint als Instrument „Mendelejew" (Hersteller TAUREON) | offen |
| 2 | Lädt auf einer Instrumentenspur ohne Fehlermeldung | offen |
| 3 | Fenster öffnet, Regler und Beschriftung vollständig sichtbar, nichts überlappt | offen |
| 3a | Neu in 0.1.3: Ringe und Gruppennamen der Anreger farbig (Envelope und Bow weiß, Blow magenta, Strike türkis), die übrigen orange; Farben gut lesbar, gefallen | offen |
| 4 | Fenster lässt sich an der Ecke ziehen (50 bis 200 %) | offen |
| 4a | Neu in 0.1.5: Griff-Feld unten rechts (drei Striche). Mauszeiger wird zum Diagonalpfeil, die Striche leuchten; Ziehen skaliert das Fenster flüssig von 50 bis 200 %, die Ecke bleibt unter der Maus, auch über den Fensterrand hinaus. Mit und ohne Klaviatur sitzt der Griff in der Fensterecke und verdeckt nichts | offen |
| 5 | MIDI-Keyboard: jede Taste schlägt an (Standardklang: Strike) | offen |
| 6 | Loslassen der Taste: Bow/Blow klingen aus (Bow oder Blow aufdrehen, Contour mittig) | offen |
| 7 | Anschlagdynamik hörbar; Regler Velocity auf 0 %: alle Töne gleich laut | offen |
| 8 | Pitch-Rad verstimmt um ±2 Halbtöne und kehrt zurück | offen |
| 9 | Bildschirm-Klaviatur spielt; Taste KEYS blendet sie aus und ein | offen |
| 9a | Start C3–C5; << und >> in Oktaven bis C2–C4 bzw. C6–C8; Notenbeschriftung und aufgenommene MIDI-Noten stimmen überein | offen |
| 9b | ENG/MOD/GEN ersetzen das Panel; KEYS funktioniert unabhängig, POLY ist derzeit deaktiviert | offen |
| 9d | Neu in 0.1.5: Tooltip erscheint auch über POLY (gesperrt) und über << bzw. >> am Ende des Bereichs; ein Klick darauf bewirkt nichts | offen |
| 9c | Projekt mit anderer Oktave und MOD/GEN speichern und neu laden; Ansicht und Bereich kommen zurück | offen |
| 10 | Legato (zweite Taste bei gehaltener erster): neuer Anschlag; Loslassen der zweiten: Rückfall auf die erste ohne Anschlag | offen |
| 10a | Neu in 0.1.1, geändert in 0.1.2: mit gedrückter Maus schnell über viele Tasten der Bildschirm-Klaviatur fahren, dann loslassen: kein Ton bleibt hängen und keiner bricht vorzeitig ab, auch nicht in einer mitlaufenden MIDI-Aufnahme | offen |

## Klang

| Nr. | Prüfung | Ergebnis |
| --- | --- | --- |
| 11 | Bow allein (Strike 0, Bow auf, Contour mittig): gestrichener Dauerton | offen |
| 12 | Blow allein: Luftrauschen durch den Resonator; über etwa 2/3 kommt die Röhre hinzu | offen |
| 13 | Strike mit Mallet von links nach rechts: Samples, Schlägel, Plektrum, Partikel | offen |
| 14 | Geometry, Brightness, Damping, Position verändern den Klang wie erwartet | offen |
| 15 | Damping: höherer Wert dämpft stärker, im Fenster wie in der Automationsspur und am MIDI-CC 23; ein mit 0.1.3 oder früher gespeichertes Projekt klingt wie vorher (sein Damping steht jetzt gespiegelt, z. B. 0,25 → 0,75) | offen |
| 16 | Space: unten trocken, Mitte breit, oben Hall; Schneeflocke neben SPACE hält den Hall, berührt den Reglerring nicht und bleibt beim Skalieren lesbar | offen |
| 16b | Neu in 0.1.5: Space ganz links: der Klang steht in der Mitte, beide Kanäle gleich laut (vorher fast nur rechts). Von 0 bis 0,1 ändert sich nichts; darüber öffnet sich die Stereobreite ohne Sprung | offen |
| 16a | Hohen verzerrten Klang erneut einstellen und Patch/MIDI-Note/Hostrate festhalten; mit schwächerem Anreger vergleichen. Volume liegt hinter der Sättigung und kann sie nicht rückgängig machen | offen |
| 17 | Kein Knacksen beim Drehen der Regler während eines Tons | offen |
| 18 | Klangvergleich mit einer bekannten Elements-Referenz (Hardware, VCV Rack), falls vorhanden | offen |

## Host

| Nr. | Prüfung | Ergebnis |
| --- | --- | --- |
| 19 | Statuszeile im Fenster zeigt die Raten: bei 48 kHz „no conversion", bei 44,1 kHz „converted, latency 49 samples" | offen |
| 20 | Projekt mit 44,1 kHz und mit 96 kHz: spielt, Tonhöhe stimmt. Neu in 0.1.1: sehr laute, helle Einstellungen werden dort hinter der Ratenwandlung bei 0 dBFS hart begrenzt; darauf achten, ob das hörbar zerrt | offen |
| 21 | Automation eines Reglers aufzeichnen und abspielen | offen |
| 22 | Projekt speichern, schließen, öffnen: alle Regler wie zuvor | offen |
| 23 | Preset der DAW speichern und laden | offen |
| 24 | Transport Stopp/Start: kein hängender Ton | offen |
| 25 | Zwei Instanzen gleichzeitig | offen |
| 26 | CPU-Last im Leerlauf und beim Spielen plausibel (Messwert im Bericht: rund 3 % eines Kerns) | offen |
| 27 | Toy Piano Classic und Kekulé laden und spielen weiterhin | offen |
