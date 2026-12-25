# Mendelejew 0.1.5 – Codeprüfung

25. Dezember 2026 · Codex · `9171a13..7618fc5` auf `elements-0.1.5`

Der trockene Klang ist jetzt zentriert. Die Prüfung ergab zwei Befunde zum Resize-Griff und zur Hallfahne bei SPACE-Wechseln.

## Befunde

### EL-R07 · P3 · Kleine Griffbewegungen können das native Fenster ohne Host-Callback skalieren

Rundet der neue Zoom auf dieselbe ganzzahlige Fenstergröße, ruft `Resize()` direkt `LayOut()` auf. Dieses wendet den neuen, ungerundeten Zoom mit `CFrame::setZoom()` an. Das eingebundene VSTGUI ruft dabei selbst `setSize()` für eine Zwischengröße auf. Auf Windows schneidet `Win32Frame::setSize()` deren Nachkommastellen ab, bevor es `SetWindowPos()` aufruft. Damit kann das Kindfenster vorübergehend um einen Pixel schrumpfen, bis der folgende `frame->setSize(width, height)` die bestätigten Abmessungen wiederherstellt. Der VST3-Host hat in diesem Pfad keinen Aufruf von `resizeView()` oder `onSize()`.

Beispiel bei 100 % ohne Tastatur und einer Größe von 724 × 344. Eine Griffbewegung um einen Pixel nach oben projiziert auf ungefähr 723,61 × 343,82. Die gerundete Anfrage bleibt bei 724 × 344. Ein lokaler Test des übernommenen Griffcodes im 0.2.0-Build protokollierte im Win32-Kindfenster die Breiten 723 und 724. `IPlugView::getSize()` meldete vor und nach dem Zug jeweils 724. Bei identischer gerundeter Größe sollte der Griff keinen neuen Frame-Zoom anwenden.

Fundstellen `source/editor.cpp` (`LayOut`, `Resize`, `SetZoom`), SDK `vstgui/lib/cframe.cpp:248`, `vstgui/lib/platform/win32/win32frame.cpp:324`, `pluginterfaces/gui/iplugview.h:112`.

### EL-R08 · P3 · Ein Wechsel von trocken auf Hall kann auch rechts anders klingen

Der Clamp ändert bei SPACE unter 0,1 das Signal auf `aux`. Der Reverb mischt seinen Ausgang dort mit Faktor null bei, führt seine Delay-Schleifen aber mit der Summe von `main` und `aux` als Eingang fort. Bei einem anschließenden Wechsel über 0,6 wird deshalb ein anderer Hallzustand hörbar. Das schränkt die Aussage zur Sample-Gleichheit oberhalb von 0,1 auf Verläufe ein, bei denen der DSP vorher kein geändertes Eingangssignal erhalten hat.

Ein separater Testtreiber hielt einen Ton für 300 Quanten bei SPACE 0 und setzte SPACE dann auf 1. Bei 32, 48 und 96 kHz stimmte der rechte Kanal im trockenen Abschnitt zwischen 0.1.4 und 0.1.5 bitweise überein. Nach dem Wechsel änderten sich die Hashes beider Kanäle bei allen drei Raten. Mit Start bei SPACE 0,1 waren beide Versionen auch im Hallabschnitt gleich. Die Korrektur des trockenen Stereobilds bleibt damit wirksam. Der Randfall gehört in die Beschreibung der Klangkompatibilität.

Fundstellen `engine/engine.cpp` (`Impl::UpdatePatch`), `core/elements/dsp/part.cc:176`, `core/elements/dsp/part.cc:244`, `core/elements/dsp/fx/reverb.h:152`.

## Weitere Prüfpunkte

- **SPACE und Freeze.** Bei 0,1 rundet die Multiplikation `0.1f * 20.0f` mit dem aktiven MSVC-Modell `/fp:precise` auf 2. `raw_gain`, `spread` und der Hallanteil sind null. Der Prüfer bestätigte die Kanalgleichheit für Startwerte 0 und 0,1 bei allen drei Raten. Die Eingänge der Bypass- und Panic-Pfade sind in dieser Engine beide stumm. Hallzeit, Diffusion, Tiefpass und Freeze-Schwelle ändern sich bei einem SPACE-Wert unter 0,1 durch den Clamp nicht. Die Steuerkurven treffen sich bei 0,1 stetig. Freeze nutzt weiter den geglätteten Zielwert und die vorhandene Schwelle bei 1,75. Das unterste Zehntel bleibt bewusst ohne eigene Klangänderung.
- **Tooltips.** Das linke Mausereignis wird bei deaktiviertem Button vor dem Callback beendet. In den betroffenen POLY- und Oktavflächen liegt kein weiterer bedienbarer Regler. Der VSTGUI-Hit-Test findet die deaktivierten Buttons weiterhin. `SetEnabled` invalidiert jede Änderung ihrer Darstellung. Die Tastatursichtbarkeit wird über `setVisible` aktualisiert. Der Wechsel der Oktave innerhalb des gültigen Bereichs ändert die Darstellung der Buttons nicht.
- **Griff, Reentranz und Ablehnung.** Bei einer Anfrage mit geänderter ganzzahliger Größe bleibt `rect` bis `onSize()` gültig. Gibt `resizeView()` eine Ablehnung ohne `onSize()` zurück, setzt `SetZoom` den vorherigen Zoom wieder ein. Das eingebundene SDK verlangt `onSize()` im selben Aufrufstapel. Ein Host, der vorher Erfolg meldet und später oder gar nicht antwortet, kann zwischenzeitlich eine alte Größe und einen neuen gespeicherten Zoom hinterlassen. Beim synchronen Rückruf hält der VSTGUI-Dispatch die Ansicht während der Mausbewegung fest. Der Handler verwendet nach dem Rückruf keine alte Griffgeometrie. Die inverse Ereignistransformation und die Multiplikation mit dem Frame-Zoom heben sich bis auf Rundung auf. Bei festem Fensterursprung bleibt dieselbe Mausposition stabil. `ConstrainEditorSize` erhält die Projektions- und Rundungsreihenfolge. `ForgetViews()` gibt die geliehenen View-Zeiger auf.
- **Prüfprogramm.** Das geänderte `CHECK` leert den Diagnose-Stream vor `std::_Exit(1)`. Dadurch läuft im Fehlerfall keine statische VSTGUI-Aufräumroutine mehr.

## Verifikation

Eigenes Release-Build mit Visual Studio 2026 Build Tools, MSVC 19.51 und dem eingebundenen SDK `9fad977`. Der Quellstand stammt aus einem Archiv von `7618fc5`. Build und Tests liegen unter `.work/elements-0.1.5/review-codex-015`. Der Steinberg-Validator bestand 47 von 47 Prüfungen. CTest bestand alle vier Tests (`elements.dsp`, `elements.engine`, `elements.plugin`, `elements.provenance`) in 152 s bei paralleler Ausführung. Optik und DAW-Verhalten bleiben Teil der manuellen DAW-Prüfung.
