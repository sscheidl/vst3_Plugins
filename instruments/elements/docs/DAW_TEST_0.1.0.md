# DAW-Prüfliste: Mendelejew 0.2.3 (Projekt Elements)

Gilt für 0.2.3: Korrekturen aus dem Codex-Review und seinen Nachprüfungen
(0.1.2), Reglerfarben (0.1.3), Oktavtasten, Damping-Richtung und Navigation
(0.1.4), Stereobild bei kleinem Space, Tooltips gesperrter Tasten und
Griff-Feld (0.1.5), Polyphonie (0.2.0, Abschnitt „Polyphonie"), Korrekturen
aus Codex' Prüfung von 0.1.5 und 0.2.0 (0.2.1, Nr. P13 bis P15 und 4b) und
aus seinen Nachprüfungen von 0.2.1 und 0.2.2 (0.2.2 und 0.2.3, Nr. P16;
0.2.3 hat keinen eigenen Schritt, seine zwei Fälle sind am Instrument kaum
gezielt herzustellen); der Dateiname bleibt der der ersten Fassung.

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
| 4b | Neu in 0.2.1: Griff-Feld sehr langsam ziehen, Pixel für Pixel: der Fensterrand springt nicht kurz um einen Pixel zurück | offen |
| 5 | MIDI-Keyboard: jede Taste schlägt an (Standardklang: Strike) | offen |
| 6 | Loslassen der Taste: Bow/Blow klingen aus (Bow oder Blow aufdrehen, Contour mittig) | offen |
| 7 | Anschlagdynamik hörbar; Regler Velocity auf 0 %: alle Töne gleich laut | offen |
| 8 | Pitch-Rad verstimmt um ±2 Halbtöne und kehrt zurück | offen |
| 9 | Bildschirm-Klaviatur spielt; Taste KEYS blendet sie aus und ein | offen |
| 9a | Start C3–C5; << und >> in Oktaven bis C2–C4 bzw. C6–C8; Notenbeschriftung und aufgenommene MIDI-Noten stimmen überein | offen |
| 9b | ENG/MOD/GEN ersetzen das Panel; KEYS funktioniert unabhängig; POLY wechselt kein Panel (seit 0.2.0 Stimmenzahl, siehe Abschnitt „Polyphonie") | offen |
| 9d | Neu in 0.1.5: Tooltip erscheint auch über einer gesperrten Taste, also << bzw. >> am Ende des Bereichs; ein Klick darauf bewirkt nichts (POLY ist seit 0.2.0 nicht mehr gesperrt) | offen |
| 9c | Projekt mit anderer Oktave und MOD/GEN speichern und neu laden; Ansicht und Bereich kommen zurück | offen |
| 10 | Legato (zweite Taste bei gehaltener erster): neuer Anschlag; Loslassen der zweiten: Rückfall auf die erste ohne Anschlag | offen |
| 10a | Neu in 0.1.1, geändert in 0.1.2: mit gedrückter Maus schnell über viele Tasten der Bildschirm-Klaviatur fahren, dann loslassen: kein Ton bleibt hängen und keiner bricht vorzeitig ab, auch nicht in einer mitlaufenden MIDI-Aufnahme | offen |

## Polyphonie (neu in 0.2.0)

| Nr. | Prüfung | Ergebnis |
| --- | --- | --- |
| P1 | Taste POLY zeigt nach dem Laden „MONO" und ist nicht hervorgehoben; Klick schaltet weiter auf POLY 2, 4, 8, 16 und wieder MONO, Rechtsklick zurück; ab 2 Stimmen leuchtet die Taste; die Beschriftung „POLY 16" passt in die Taste, auch bei 50 % und 200 % | offen |
| P2 | MONO spielt wie bisher: Legato mit neuem Anschlag, Rückfall auf die gehaltene Taste (Nr. 10) | offen |
| P3 | POLY 8: Akkorde klingen vollständig, jede Taste lässt nur ihren Ton los, Töne klingen nach dem Loslassen aus | offen |
| P4 | POLY 2, drei Tasten nacheinander halten: der älteste Ton weicht dem neuen; kein Knacksen, das stört | offen |
| P5 | Dieselbe Taste mehrfach anschlagen (POLY 8): klingt wie ein Instrument, das wieder angeschlagen wird, nicht wie sich stapelnde Töne | offen |
| P6 | Laute, dichte Akkorde mit 8 und 16 Stimmen: Pegel und Sättigung brauchbar? Wenn es zu schnell zerrt: bitte Klang und Anschlag notieren (die Stimmen werden ungekürzt addiert, wie bei Kekulé) | offen |
| P7 | CPU-Anzeige der DAW bei 8 und 16 klingenden Stimmen, mit Bow/Blow/Strike gleichzeitig und Hall; nach dem Ausklingen geht die Last wieder zurück | offen |
| P8 | Stimmenzahl während klingender Töne ändern: kein Knacks, bleibende Töne laufen weiter | offen |
| P9 | Freeze mit mehreren Stimmen: jeder gehaltene Hall bleibt stehen; neue Töne spielen darüber | offen |
| P10 | Projekt mit POLY 8 speichern und neu laden: Stimmenzahl kommt zurück; ein Projekt aus 0.1.5 oder früher lädt mit MONO und klingt wie vorher | offen |
| P11 | Polyphony erscheint in der Parameterliste des Hosts als Liste 1/2/4/8/16, lässt sich dort aber nicht automatisieren | offen |
| P12 | Pitch-Rad und Regler wirken auf alle Stimmen gleichzeitig | offen |
| P13 | Neu in 0.2.1: Im Piano-Roll zwei überlappende Noten gleicher Tonhöhe (POLY 2 oder mehr, gestrichener Klang): das Ende der ersten beendet die zweite nicht; in MONO ebenso | offen |
| P14 | Neu in 0.2.1: Bildschirmtaste halten und dieselbe Note vom MIDI-Keyboard spielen und loslassen: die Bildschirmtaste klingt weiter (ab POLY 2 als zweite Stimme) | offen |
| P15 | Neu in 0.2.1: Akkord halten, POLY schnell herunter- und wieder hochschalten, weiterspielen: Tasten der weggefallenen Stimmen sind vergessen (neu anschlagen), die übrigen gehaltenen Töne bleiben; kein Knacks | offen |
| P16 | Neu in 0.2.2: POLY 2, gestrichener Klang. Im Piano-Roll zwei überlappende Noten gleicher Tonhöhe und während beider eine dritte, andere Note (sie nimmt der ersten die Stimme): Am Ende der ersten Note klingt die zweite weiter, bis zu ihrem eigenen Ende; nichts bleibt hängen | offen |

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
