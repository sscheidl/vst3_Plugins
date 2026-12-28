# Instruments

Plug-ins that turn MIDI into sound. They register in the VST3 category
`Instrument`. Herschel makes no sound of its own: it edits a hardware synth and passes that
synth's audio through. None of the others reads audio so far (Messier has a sidechain
input for its next version).

The [Eurorack Pilot](eurorack-pilot/) is an opt-in developer template with
interchangeable voice engines and effects.

| Project | Origin | Status |
| --- | --- | --- |
| [toy-piano-classic](toy-piano-classic/) | Port of `instruments/toy-piano` from Daisy-Seed | 0.3.2: builds, validated, tested and code-reviewed; 0.1.0 loads in Studio One, not yet listened to |
| [torus-classic](torus-classic/) | Kekulé: port of `instruments/physical-modeling` (Rings/Torus) from Daisy-Seed, without its reverb | 0.4.2: modulation (two LFOs, envelope, sample & hold, mixer; five knobs with a modulation ring each), with the fixes for Codex's reviews of 0.4.0 and 0.4.1; builds, validated and tested automatically; released by Codex, not tried in a DAW yet. 0.3.1 (4, 8 or 16 voices, octave keys, no Plug-in Nap) was released by Codex; 0.1.0 loads and plays in Studio One |
| [elements](elements/) | Mendelejew: port of the Mutable Instruments Elements DSP from pichenettes/eurorack, at a true internal 48 kHz | 0.2.3: up to 16 voices, octave keys, resize grip, Damping as in Kekulé, true 48 kHz Elements DSP; builds, validated and tested automatically; released by Codex; not tried in a DAW yet. An earlier build played in Studio One |
| [messier](messier/) | Messier: port of the granular looper `instruments/granular` (Nebulae on Daisy 0.2.2) from Daisy-Seed, file source only | 1.0.0-beta.2: granular looper and phase vocoder on a WAV file, bit-exact against the firmware core; round window with galaxies or the waveform, nine looks, one-octave keyboard; builds, validated and tested automatically; released as a GitHub pre-release; played in Studio One |
| [herschel](herschel/) | Herschel (working title): editor for the Behringer UB-Xa D, written here on top of the TAUREON MIDI Engine | 0.1.0: editor for the Behringer UB-Xa D, read only: reads and shows patches, `.syx` files, audio pass-through; builds, validated and tested automatically; not yet connected to a synth, not tried in a DAW |
