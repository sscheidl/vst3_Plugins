# DAW test list: Torus Classic 0.1.0 (Kekulé since 0.2.2)

The automatic tests and Steinberg's validator cannot answer these questions:
they need the three hosts and ears.

## Results so far

**2026-11-14, version 0.1.0, Studio One** (reported by the user; the host is
identified from a picture of its performance monitor, its version and the
sample rate were not stated):

* The plug-in loads and is displayed correctly (1.1).
* Screen keys and knobs work (1.10, 2.1); MIDI works, the pitch wheel
  included (1.2, 2.6).
* After saving, the plug-in loads again with the saved settings (3.1; window
  size and keyboard were not mentioned).
* The CPU load is negligible: the host's monitor shows 02 for the instrument.
* The monitor shows a plug-in latency of 1.1 ms, which is the 49 samples the
  plug-in reports at 44.1 kHz (5.3, in part).

Not reported yet: each of the six models by itself, automation (2.4, 2.5),
the CCs (2.7), several instances, export, resizing and display scales, and
everything in Waveform and Live. Version 0.1.0 told the host of every knob
edit twice (fixed in 0.1.1); recording automation by moving a knob (2.4) is
worth trying again with a later build.

Hosts: **Studio One 7**, **Tracktion Waveform 14**, **Ableton Live 12 Lite**.
Note per item and host: ok, or what happened. A crash or a hang ends the test
for that host; note the last step.

## New in 0.4.0 to 0.4.2, to try

The modulation. Nothing of this has been seen or heard by anyone yet: the
automatic tests check what the controls do and what reaches the engine, not
how the rings, arcs and the MOD page look or whether the result is musical.

| # | Step | Expected | S1 | Waveform | Live |
| --- | --- | --- | --- | --- | --- |
| 10.1 | Open a project saved with 0.3.1 | Sounds as it did; every ring is dim; the lock is now at the lower left of TUNE | | | |
| 10.2 | Look at the ENG page at 50 %, 100 % and 200 % window size | Eight knobs with names and values; a small ring at the lower right of TUNE, STRUCTURE, BRIGHTNESS, DAMPING, POSITION and none at EXCITATION, FILTER, VOLUME; nothing overlaps, nothing is cut off | | | |
| 10.3 | Click the ring at BRIGHTNESS, choose LFO 1; drag the ring upwards | A list of nine entries opens below the ring. With a source the ring lights up; dragging grows an arc on the ring, an amber arc appears around the knob and a white dot runs along it; the sound gets brighter and darker once a second | | | |
| 10.4 | Rest the mouse on that ring; Ctrl+click it; turn the mouse wheel over it | The tooltip reads "Brightness ← LFO 1, +40 %" or the like (the arrow shows as an arrow). Ctrl+click: depth 0, the knob's arc goes, the ring stays lit. Wheel: 1 % per notch | | | |
| 10.5 | Click **MOD** beside the title, then **ENG** | Five boxes: LFO 1, LFO 2, ENV, S&H, MIX. The window keeps its size; voices, KEYS and the keyboard stay. Nothing overlaps at 50 %, 100 %, 200 % | | | |
| 10.6 | LFO 1: turn RATE and SHAPE; switch SYNC on and turn RATE again | Free: 0.05 to 20 Hz. With SYNC the value reads as a note value ("1/4", "1/8T", "2 bars") and the knob moves in steps, one per notch of the mouse wheel (since 0.4.1). Each shape is audible on a modulated Brightness | | | |
| 10.7 | SYNC on, start the song, loop two bars | The modulation is the same in every pass of the loop, and in time with the click, at the song's tempo and not at 120 BPM. Stop: it runs on at the tempo, S&H without a jump (since 0.4.1) | | | |
| 10.8 | RETRIG on, play single notes | Every note starts the wave at the same point | | | |
| 10.9 | ENV on Structure, depth +60 %: hold a key, let go; play legato | The knob's dot rises with the key, falls to the sustain level and returns after the release. A second key while the first is held starts the attack again without a jump | | | |
| 10.10 | S&H on Tune with the lock closed, then open | Closed: random notes of the chromatic scale within an octave around the knob. Open: random pitches in between. SMOOTH glides | | | |
| 10.11 | MIX: A = LFO 1 at +100 %, B = Wheel at +100 %, mode A x B; MIX on Position | No movement with the wheel down; the wheel fades the LFO in | | | |
| 10.12 | Wheel and aftertouch of the master keyboard as sources | Both arrive (the host must pass CC 1 and channel pressure on; note if one does not) | | | |
| 10.13 | Velocity on Brightness: play soft and hard | Hard notes are brighter | | | |
| 10.14 | Damping with a positive depth | More damping at the top of the swing: a positive depth shortens the sound | | | |
| 10.15 | Automate a depth ("Brightness Mod Depth") and a rate in the host | Both are offered and move ring and knob. Sources, shapes and switches are not offered for automation | | | |
| 10.16 | Save with modulation and the MOD page open, reopen | Every setting and the page are back; the mod wheel starts at 0 | | | |
| 10.17 | CPU figure with all five knobs modulated, 16 voices | Barely more than without modulation; note both figures | | | |
| 10.18 | Listen for zipper noise or clicks with a square LFO or S&H on each of the five knobs, each model | None; the steps are rounded off within about 5 ms | | | |
| 10.19 | Say what you would change | The depth of Tune (12 semitones), the note values, the size and place of the rings, the layout of the MOD page, the colours of arc and dot | | | |

## New in 0.3.0 and 0.3.1, to try

Voices, the lock, the colours and the octave keys. Plug-in Nap is not
supported since 0.3.1 (the steps about it are gone); 9.6 only checks that
nothing is cut off if Studio One naps the plug-in anyway.

| # | Step | Expected | S1 | Waveform | Live |
| --- | --- | --- | --- | --- | --- |
| 9.1 | VOICES at 4: play five and more notes | The fifth takes over the first, as before | | | |
| 9.2 | VOICES at 16: hold a long Damping, play up to sixteen notes, also as one chord | All ring together; none is taken over before the seventeenth; no clipping, the meter stays at −6 dBFS or below | | | |
| 9.3 | Each of the six models with 16 voices, dense chords | Sounds like the model with four voices, only fuller; note the CPU figure with all sixteen ringing | | | |
| 9.4 | While sixteen notes ring, switch VOICES to 4, then back to 16 | To 4: most notes end at once without a click, up to four ring on. To 16: nothing changes, the next notes add to the sound | | | |
| 9.5 | Save the project with VOICES at 8, reopen; open a project saved with 0.2.x | 8 is back; the old project has 4 and sounds as it did. The host's automation list does not offer Polyphony | | | |
| 9.6 | Studio One, Plug-in Nap on: Modal Resonator, Damping at 0.25, one loud note, listen until it has gone; then play again | The tail fades without a step or a cut, the next note sounds at once. Note whether a moon ever appears beside Kekulé | | | |
| 9.7 | Octave keys: click **>>** twice, **<<** four times, then **>>** again | The C labels go C5…C7, C6…C8, then down to C2…C4; at either end the key dims and does nothing. Notes sound at the shown pitch | | | |
| 9.8 | Save with the keyboard at C5…C7, reopen; open a project saved with 0.3.0 or before | C5…C7 is back; the old project shows C3…C5 | | | |
| 9.9 | The lock beside TUNE: click it, turn TUNE, rest the mouse on it | Closed and grey: whole semitones. Open and amber: decimals. A tooltip says so. Sharp at 50 %, 100 % and 200 % window size and at each display scale | | | |
| 9.10 | Automate "Tune Free" in the host, or switch it in the parameter list | The lock opens for On and closes for Off | | | |
| 9.11 | Look at the knob rings, beside Mendelejew | TUNE, FILTER, VOLUME white; STRUCTURE, BRIGHTNESS, DAMPING magenta; POSITION, EXCITATION turquoise, in the same shades as Mendelejew. Readable on the dark background; say if the assignment or a colour should change | | | |

## New in 0.2.0, to try

| # | Step | Expected | S1 | Waveform | Live |
| --- | --- | --- | --- | --- | --- |
| 8.1 | Turn Damping up | The sound gets shorter; fully down it sustains | | | |
| 8.2 | Turn Tune with FREE off, then with FREE on (since 0.3.0: the lock closed, then open) | Whole semitones with a whole-number display; continuous with decimals | | | |
| 8.3 | Close the FILTER knob while notes ring, then open it fully | The sound gets darker; fully open reads "off" and sounds as without filter | | | |
| 8.4 | Play the loudest settings you found (hard chords, FM, high Brightness) | The host's meter never passes −6 dBFS; no clipping. Note whether the limiter is audible | | | |
| 8.5 | Route the plug-in's "MIDI Out" to another track or record it; click screen keys | Notes arrive with the length the key was held | | | |
| 8.6 | Open a project saved with 0.1.0 | Sounds as before (apart from the limiter); Damping knob shows the mirrored value | | | |
| 8.7 | Record automation by moving a knob (2.4 again) | One clean automation pass; 0.1.0 reported every knob edit twice | | | |
| 8.8 | 0.2.1: play with FILTER half closed, open it fully, wait in silence, close it again | No short burst of old sound when closing it again | | | |
| 8.9 | 0.2.2: remove `Torus Classic.vst3`, install `Kekule.vst3`, rescan | Listed once, as **Kekulé** with the accent, vendor TAUREON; the window title reads Kekulé | | | |
| 8.10 | 0.2.2: open a project saved with Torus Classic | The instrument loads as Kekulé with its settings; no "plug-in missing" | | | |

## Before starting

1. The folder `Kekule.vst3` (up to 0.2.1 `Torus Classic.vst3`) from
   `out/torus-classic-<version>/` belongs in a VST3 folder, and only one of
   the two: they carry the same class IDs. On the development machine the
   test builds belong in `C:\Program Files\Common Files\VST3\` since
   2026-11-15, beside the other plug-ins, so that Studio One finds them
   (copying there needs administrator rights). The per-user folder
   `%LOCALAPPDATA%\Programs\Common\VST3\`, used on 2026-11-14, is empty
   again: never keep the bundle in both. Elsewhere either folder will do.
2. Compare its files with `SHA256SUMS.txt` in that folder if in doubt about
   the copy.
3. Let the host rescan. Expected entry: **Kekulé** (up to 0.2.1 **Torus
   Classic**), vendor TAUREON, instrument.

## 1. Loading and playing

| # | Step | Expected | S1 | Waveform | Live |
| --- | --- | --- | --- | --- | --- |
| 1.1 | Scan, then put the plug-in on an instrument track | Listed as instrument; window opens; no error | | | |
| 1.2 | Play single notes from a MIDI keyboard, model 1 | A struck, ringing tone; louder with higher velocity | | | |
| 1.3 | Release keys | The tone rings on and decays; releasing changes nothing | | | |
| 1.4 | Each of the six models: single notes, a four-note chord, a fast run | Six clearly different sounds; no dropouts, clicks or stuck noise | | | |
| 1.5 | Five and more notes in succession (VOICES at 4) | The fifth replaces the oldest; never more than four tones | | | |
| 1.6 | Model 6 (Stereo Strings), turn Position | The stereo image changes; on headphones the right channel is out of phase at 0.5 | | | |
| 1.7 | Lowest and highest keys of the keyboard | Sound, no noise bursts | | | |
| 1.8 | Damping fully up, strike, wait | Long sustain; with strings and FM it does not end by itself | | | |
| 1.9 | Change the model while notes ring | A short fade, then the new model; no click | | | |
| 1.10 | Screen keyboard: click and drag across keys | Notes sound; keys light while held | | | |

## 2. Parameters, automation, MIDI controllers

| # | Step | Expected | S1 | Waveform | Live |
| --- | --- | --- | --- | --- | --- |
| 2.1 | Turn each of the seven knobs while notes ring | Audible, smooth change; value text follows | | | |
| 2.2 | Host's generic parameter list | Twelve parameters since 0.3.0: eight knobs, Model (list of six names), Pitch Bend, Tune Free (Off, On), Polyphony (4, 8, 16) | | | |
| 2.3 | Type values into the host's parameter fields | `-7.5` for Tune, a model name, `50 %` for Volume are accepted; nonsense is refused | | | |
| 2.4 | Record automation by moving a knob, play back | The knob moves; the sound follows | | | |
| 2.5 | Draw a Model automation step and a Tune ramp | Model switches at the step; Tune glides | | | |
| 2.6 | Pitch wheel | ±2 semitones on ringing notes; back to pitch when released | | | |
| 2.7 | CC 20 to 25, 28, 33 from a controller | Tune, Structure, Brightness, Damping, Position, Excitation, Model, Volume move | | | |
| 2.8 | Notes on MIDI channels other than 1 | Sound as on channel 1 | | | |

Hosts decide whether pitch wheel and CCs reach a VST3 plug-in. If 2.6 or 2.7
does nothing, note whether the host offers a MIDI-learn or mapping page.

## 3. Saving and loading

| # | Step | Expected | S1 | Waveform | Live |
| --- | --- | --- | --- | --- | --- |
| 3.1 | Change all knobs and the model, resize the window, hide the keyboard; save, close, reopen the project | All eight values, window size and keyboard are back | | | |
| 3.2 | Save a host preset, change values, load the preset | Values return; ringing notes stop at the moment of loading | | | |
| 3.3 | Duplicate the track | The copy has the same values | | | |
| 3.4 | Undo and redo a knob movement | Value and knob follow | | | |

## 4. Several instances

| # | Step | Expected | S1 | Waveform | Live |
| --- | --- | --- | --- | --- | --- |
| 4.1 | Three instances with different models, played together | Each keeps its own sound and settings | | | |
| 4.2 | Remove one instance while the others play | The others continue undisturbed | | | |
| 4.3 | Eight instances, four-note chords on all | Note the CPU load the host shows, and the audio buffer size | | | |

## 5. Transport, sample rates, export

| # | Step | Expected | S1 | Waveform | Live |
| --- | --- | --- | --- | --- | --- |
| 5.1 | Start, stop, loop, jump while notes ring | No crash; note whether tails are cut at stop (the host's choice) | | | |
| 5.2 | A recorded MIDI clip with tight chords, at 48 kHz | Timing sounds right; no flams beyond a strummed feel on dense chords | | | |
| 5.3 | Switch the audio device to 44.1 kHz and to 96 kHz | Same pitch and character as at 48 kHz; the host shows a plug-in delay near 1 ms | | | |
| 5.4 | Buffer sizes 64, 256 and 1024 | No difference in sound; no dropouts | | | |
| 5.5 | Export the clip offline twice | The two files are identical (compare in the host or by checksum) | | | |
| 5.6 | Export, then compare with real-time playback by ear | Same notes, same sound | | | |
| 5.7 | Freeze or bounce the track, if the host has it | Result as played | | | |

## 6. Window and display

| # | Step | Expected | S1 | Waveform | Live |
| --- | --- | --- | --- | --- | --- |
| 6.1 | Open, close, reopen the window several times, also while playing | Always opens with current values; no crash | | | |
| 6.2 | Drag an edge and a corner of the window | Scales between 50 % and 200 %, keeps its shape; note if the host does not allow resizing | | | |
| 6.3 | KEYS off and on | The window shrinks and grows; if the host refuses, the keyboard stays as it was | | | |
| 6.4 | Windows display scale 100 %, 125 %, 150 % (and a second monitor with another scale, if there is one) | Sharp, complete, nothing cut off | | | |
| 6.5 | Ctrl+click and mouse wheel on knobs | Reset to default; small steps | | | |

## 7. Listening

Compare with the Daisy kit running *Physical Modeling* with Dry/Wet fully
dry, same model and knob positions, if the kit is at hand.

| # | Question | Notes |
| --- | --- | --- |
| 7.1 | Do the six models sound like the kit's, dry? | |
| 7.2 | Is the level sensible next to other instruments? | |
| 7.3 | Any clicks, zipper noise or aliasing when turning knobs or bending? | |
| 7.4 | Is the missing reverb acceptable with a DAW reverb behind it? | |

## Reporting

For anything unexpected: host and version, sample rate, buffer size, the step
number, and what was seen or heard. A saved project that shows the problem
helps most.
