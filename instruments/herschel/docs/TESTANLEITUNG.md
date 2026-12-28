# Erster Test am UB-Xa D

Dauer: etwa 15 Minuten. Version 0.1.0 liest nur. Sie sendet dem Synth ausschließlich
Anfragen und Empfangsbestätigungen. **Bisher hat sie noch kein echtes Gerät gesehen.**

## Vorbereiten

1. Den Ordner `Herschel.vst3` komplett in den VST3-Ordner von Windows kopieren
   (`C:\Program Files\Common Files\VST3`, braucht Administratorrechte).
2. UB-Xa D per USB anschließen und einschalten.
3. Andere Programme schließen, die den UB-Xa D benutzen: Editoren, Synth Tools,
   Browser-Tabs mit MIDI. In Studio One den Synth für diesen Test nicht als externes
   Gerät eintragen. Sonst kann der Port belegt sein.
4. Am Synth die Firmware-Versionen notieren („Main Firmware“ und „Voice Firmware“ im
   Global-/Factory-Menü).

**Achtung:** Im selben Menü steht „Factory Defaults“. Das löscht gespeicherte Daten. Nicht
anwählen.

## Test 1: Aktuellen Sound lesen

1. In Studio One das Instrument **Herschel** laden und das Fenster öffnen.
2. **MIDI IN** und **MIDI OUT**: den UB-Xa D wählen. Passt ein Name, ist er schon
   eingetragen. Fehlt er, im Menü „Search again“ anklicken.
3. **CONNECT** klicken. Erwartet: „Ports open. Now read a patch.“
4. **READ UPPER** klicken. Erwartet: Nach weniger als einer Sekunde steht der Name des
   Sounds groß im Fenster, darunter „739 bytes“.
5. Drei Werte mit dem Display des Synths vergleichen, zum Beispiel Cutoff, Resonance und
   Filter Attack.
6. **SAVE PATCH…** klicken und die Datei aufheben.

Klappt Schritt 4 nicht, steht der Grund in der Zeile neben CONNECT. Bitte wörtlich
notieren. Danach reicht das als erster Test.

## Test 2: Weitere Daten

1. **READ LOWER**, dann **READ PROGRAM**. Was READ PROGRAM liefert, ist offen: Entweder
   erscheinen beide Sounds oder „no patch, contents not shown“. Beides ist nützlich, bitte
   mit SAVE PATCH… sichern.
2. **BANK** A und **NO.** 000 wählen, **READ STORED** klicken. Stimmt der Name mit dem
   ersten Sound von Bank A am Synth überein?
3. Am Synth im Menü „Sysex Data Dump“ eine ganze Bank senden. Im Fenster zählt die Auswahl
   rechts bis „… of 128“. Mit **SAVE ALL…** sichern. Das ist zugleich ein Backup.

## Test 3: Projekt

Projekt speichern, Studio One schließen, wieder öffnen. Der Sound muss ohne Verbindung
wieder im Fenster stehen.

## Test 4: Audio (freiwillig)

1. In Windows und im Projekt dieselbe Abtastrate einstellen. Direktes Mithören am Interface
   ausschalten, sonst ist der Synth doppelt zu hören.
2. Lautstärke niedrig. Unten bei **AUDIO IN** das Interface wählen, bei **CH** das
   Eingangspaar des Synths.
3. Spielen. Der Pegelbalken muss ausschlagen, daneben steht „Running“ mit der Zahl der
   Lücken („gaps“).
4. Fünf Minuten laufen lassen. Steigt die Zahl der Lücken? Knackt es?

Bleibt es still, bitte den Text rechts unten notieren. Danach AUDIO IN wieder auf „Off“.

## Bitte zurückmelden

- Firmware-Versionen, Main und Voice
- Für jeden Test: ging es, oder welcher Text stand im Fenster?
- Die drei verglichenen Werte: Synth und Fenster
- Die gespeicherten `.syx`-Dateien (Upper, Program, A000). Sie bleiben lokal und kommen
  nicht ins öffentliche Repository
- Ist im Fenster etwas abgeschnitten, überlappt oder unlesbar? Ein Bildschirmfoto hilft
