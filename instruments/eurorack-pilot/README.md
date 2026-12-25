# Eurorack Pilot

Entwicklervorlage für Windows-x64-VST3-Instrumente auf Basis von Mendelejews
Architektur. Der Build wählt die Module aus. VST3-Adapter, MIDI-Eingang,
Automation, Projektzustand und das optionale Entwicklerfenster werden für alle
Kombinationen aus demselben Quellcode gebaut.

## Ersten Pilot bauen

Vom Repository-Hauptverzeichnis aus, mit dem [eingerichteten VST3 SDK](../../README.md#build):

```powershell
cmake --preset windows-vs2026-x64 -DEURORACK_PILOT=ON
cmake --build --preset windows-vs2026-x64-release --target EurorackPilot test_eurorack_pilot test_eurorack_pilot_host
ctest --preset windows-vs2026-x64-release -R '^eurorack-pilot\.'
```

Der Standardbuild enthält eine Elements-Stimme mit Stereo-Delay und erzeugt
`build/windows-vs2026-x64/VST3/Release/EurorackPilot.vst3`. Der Build führt
Steinbergs Validator aus. Das Bundle lässt sich in einem VST3-Testhost öffnen.

## Module wählen

Die Optionen sind CMake-Cachewerte. Für parallele Varianten kann jeder Pilot
ein eigenes Build-Verzeichnis erhalten, etwa über `--preset windows-vs2026-x64 -B build/mein-pilot`.

| Option | Auswahl |
|---|---|
| `EURORACK_PILOT_ENGINE` | `elements` für Mendelejews Elements-DSP, `va` für die virtuell-analoge Referenzstimme, `sample` für WAV-Wiedergabe |
| `EURORACK_PILOT_FX` | `delay` oder `lowpass`, jeweils hinter der Stimmensumme |
| `EURORACK_PILOT_VOICES` | 1 bis 8 vorab angelegte Stimmen |
| `EURORACK_PILOT_MOD`, `EURORACK_PILOT_GEN` | Jeweils `ON` oder `OFF`. Referenzmodule für einen 2-Hz-Timbre-LFO und Notenwiederholung in Achteln ab dem Anschlag |
| `EURORACK_PILOT_GUI` | `ON` für das gemeinsame Entwicklerfenster, `OFF` für die Parameteransicht des Hosts |

Der Wechsel auf **VA, Tiefpass und vier Stimmen** benötigt diese Einstellungen:

```powershell
cmake --preset windows-vs2026-x64 -B build/va-pilot -DEURORACK_PILOT=ON -DEURORACK_PILOT_ENGINE=va -DEURORACK_PILOT_FX=lowpass -DEURORACK_PILOT_VOICES=4
cmake --build build/va-pilot --config Release --target EurorackPilot
```

Für einen **Sample-Pilot** beim Konfigurieren `-DEURORACK_PILOT_ENGINE=sample`,
`"-DEURORACK_PILOT_SAMPLE=D:/Samples/OneShot.wav"` und optional
`-DEURORACK_PILOT_SAMPLE_ROOT=60` setzen. Der Build bindet eine Mono- oder
Stereo-WAV-Datei mit 16-Bit-PCM ein. Die Stimme spielt sie als transponierbaren
One-Shot ab. Der Quellpfad dient dem Build und wird im Host nicht benötigt.

Für ein eigenes Plugin in seinem Build-Profil `EURORACK_PILOT_NAME`,
`EURORACK_PILOT_BUNDLE`, `EURORACK_PILOT_VENDOR`, `EURORACK_PILOT_PROCESSOR_ID`
und `EURORACK_PILOT_CONTROLLER_ID` setzen. Beide IDs sind je 32 Hex-Zeichen.
Jedes eigenständige Plugin erhält ein eigenes ID-Paar. Ein Modulwechsel kann
die Bedeutung der zusätzlichen Parameter verändern, deshalb brauchen separat
installierte Varianten eigene IDs.

## Schnittstellen

```text
MIDI / Bildschirmtasten ─┬─ direkt ──┐
                         └─ GEN ─────┴─ Stimmenverwaltung ── Stimmen ── Summe ── FX ── Output
                                                              ↑
Automation / Grundwerte ─────────────────── MOD ──────────────┘
```

- [`modules.h`](dsp/modules.h) definiert die Schnittstellen für eine Stimme
  und einen Stereo-Effekt. Eine neue Engine implementiert `MakeVoice()` und
  `EngineParameters()`, ein neuer Effekt `MakeEffect()` und `EffectParameters()`.
  Mit `EURORACK_PILOT_ENGINE_SOURCE` bzw. `EURORACK_PILOT_FX_SOURCE` lässt sich
  der Pfad zur eigenen C++-Implementierung im Build-Profil angeben.
- [`voice_bank.h`](dsp/voice_bank.h) verwaltet die polyphonen Stimmen, die
  Noten-IDs und die Summierung. Wenn alle Stimmen belegt sind, übernimmt die
  neue Note die älteste Stimme. Beim Wiederverwenden eines Slots endet dessen
  bisheriger Nachklang. Jede Stimme wird vor Beginn der Audioberechnung vorbereitet.
- [`modulation.h`](dsp/modulation.h) und [`generator.h`](dsp/generator.h) sind
  unabhängig von Audio-Engine und VST3. Der LFO wirkt auf den abgeleiteten
  Timbre-Wert. GEN wiederholt die zuletzt angeschlagene, noch gehaltene Note im
  Host-Tempo oder bei 120 BPM. Die Phase beginnt am Anschlag.
  Eigene Varianten für Stimmenverwaltung, MOD oder GEN lassen sich über
  `EURORACK_PILOT_POLY_HEADER`, `EURORACK_PILOT_MOD_HEADER` und
  `EURORACK_PILOT_GEN_HEADER` auswählen. Die Header liefern jeweils dieselbe
  öffentliche Klassenschnittstelle wie die Vorlage.
- [`rack.h`](dsp/rack.h) verbindet die Module. Der Adapter aus Mendelejew
  übersetzt Host-Blöcke und Sample-Offsets in 24 Samples lange Quanten bei
  48 kHz, wandelt das Ausgangssignal auf die Host-Rate und meldet seine Latenz.
  Neue Engines füllen pro Aufruf genau ein Stereo-Quantum.
- [`vst3/`](vst3/) enthält die VST3-Hülle und das gemeinsame Entwicklerfenster
  mit Mendelejews Bildschirmklaviatur. Die Grundregler haben feste IDs.
  Engines und Effekte melden bis zu acht bzw. vier zusätzliche Parameter
  mit Namen und Startwert. Host und GUI erstellen daraus automatisch Regler.

Die Elements-Variante ist ein Pilotprofil. Sie verwendet Mendelejews
Elements-Engine im trockenen Bereich von `SPACE`. Bei diesem Profil sitzen
die austauschbaren Effekte hinter der Stimmensumme. Mendelejew 0.1.4 ist
weiterhin das Instrument mit seiner vollständigen `SPACE`- und
`Freeze`-Bedienung.
