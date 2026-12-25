# Standardvorlage für Plug-in-Oberflächen

Beschlossen am 19. November 2026. Der moderne Messier-Entwurf in Graphit mit violettem Sternennebel ist die visuelle Referenz für Messier und der Ausgangspunkt für weitere eigene Plug-in-Oberflächen.

![Freigegebene Messier-Referenz](gui/Messier-Graphit-Referenz.png)

## Layout

- Ein kompakter Kopf zeigt den Produktnamen und die direkt benötigten Aktionen. Eine vorhandene Dateianzeige steht im selben Bereich.
- Das Hauptdisplay führt den Blick. Für Messier ist das die breite, horizontale Messplatte mit Zeitachse, Wellenform, violettem Nebel und hellen Grains. Andere Plug-ins zeigen dort ihr jeweils wichtigstes Signal oder ihren wirksamen Zustand.
- Primäre Regler stehen in flachen, logisch zusammengehörenden Gruppen. Gleiche Bedienelemente teilen Größe, Raster, Zeiger und Beschriftungsstil. Schmale Trennlinien genügen.
- Sekundäre Parameter stehen im gemeinsamen Bereich **DETAILS**, sofern das Plug-in welche hat. Bei neuen Instanzen ist der Bereich eingeklappt. Auf- und Zuklappen lässt ihre Werte und Automation erhalten. Die wesentlichen Regler bleiben erreichbar.
- Vorhandene Klaviatur und Oktavtasten bilden den unteren Abschluss. Tasten derselben Ebene verwenden konsistente Maße, aktive und gesperrte Zustände sind an Form und Kontrast erkennbar.

## Visuelle Regeln

| Rolle | Richtwert | Wirkung |
| --- | --- | --- |
| Grundfläche | `#15171C` | Ruhiges, mattes Graphit |
| Bedienflächen | `#22262D` | Leicht angehoben, dezente Kanten |
| Displayglas | `#0D1120` | Dunkler Hintergrund für Wellenform und Licht |
| Beschriftung und Zeiger | `#F2F1EF` | Hohes Kontrastniveau |
| Nebenbeschriftung | `#B4BED0` | Ruhig und gut lesbar |
| Regelwerte und aktive Akzente | `#AFACF5` | Helles, gedämpftes Blauviolett |
| Position und Loop-Grenzen | `#FFAA58` | Gezielter warmer Kontrast |

Regler aus satiniertem, dunklem Graphit mit hellem Zeiger und dünnem Wertbogen. Beschriftung in klarer Sans Serif, Werte mit tabellarischen Ziffern. Text, Skalen und Zustände live zeichnen. Materialien bleiben Hintergrund für die Bedienung. Die stärkste Farbe und das meiste Licht liegen im Hauptdisplay.

## Messier als erste Anwendung

- **Ein gemeinsames Layout für alle Presets.** Slate, Silver, Copper und Photo plate verwenden dieselben Positionen, Maße, Reihenfolgen und Bedienelemente. Die Presets liefern andere Materialien und Farbtöne. Unterschiede in der Darstellung folgen der gleichen Bedeutung, zum Beispiel helle Beschriftung auf dunklem und dunkle Beschriftung auf hellem Glas.
- Primäre Gruppen von links nach rechts **SPRAY · SPEED · LOOP SIZE**, **DENSITY · PITCH · OVERLAP · WINDOW**, **BLEND · VOLUME**. FREEZE und RESET stehen rechts bei den Hauptreglern. PAN RND, DISPLACE, PITCH RND, SIZE RND und MASK stehen unter DETAILS.
- **Eine gemeinsame horizontale Abbildung** für Zeitachse, Wellenform, START und Loop. Bei festem START-Wert soll der Griff genau über derselben Datei-Koordinate wie die linke Loop-Klammer stehen. Die im Entwurfsbild versetzte Schiene wird dafür in der Umsetzung auf die Breite der Messplatte gebracht. Zeitwert und Prozent bleiben lesbar unter oder neben der Schiene, ohne deren Abbildung zu verschieben.
- Der violette Sternennebel liegt hinter der Wellenform. Zwischen den Loop-Klammern ist die Wellenform leicht aufgehellt. Helle Grain-Köpfe mit dezenten Beugungsstrahlen und sanfter Pitch-Färbung bleiben auch vor diesem Abschnitt erkennbar. Orange gehört zur Positionsmarkierung und zu den Loop-Klammern.
- Für den Einbau vorhandene Parameter, Projektzustände, Automationsspuren und Preset-IDs kompatibel halten. Die neue Richtung ist der Standard für den weiteren Ausbau des Messier-Fensters.
- Abnahme mit geladenem Sample, geöffnetem und geschlossenem DETAILS-Bereich, sichtbarer und ausgeblendeter Klaviatur sowie bei kleinem und großem Zoom. Zwischen den Farb-Presets wechseln und dabei die Positionen der Bedienelemente vergleichen.

Die PNG-Datei ist die visuelle Referenz. Für die funktionale Geometrie gilt diese Vorlage.
