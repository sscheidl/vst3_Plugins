# The UB-Xa D's dump protocol, as this editor uses it

The official SysEx guide is known to contain errors, so no single source was trusted.
This page lists what the sources agree on, where they contradict each other, and what the
editor does about it. **Nothing here has been measured on a UB-Xa D.**

## Sources

| Key | Source | Kind |
| --- | --- | --- |
| **M** | UB-Xa D user manual, V 0.0 ([PDF](https://gzhls.at/blob/ldb/b/d/8/7/89604758fea780cb9a9e6ec2a3fb83bb225c.pdf)), with its NRPN tables | official |
| **G** | Behringer SysEx guide. **Not read:** Behringer's server returned errors. Known only from search summaries | official, second hand |
| **B** | A bank of 128 patches in the 653-byte format, private | dump file |
| **P** | Four public banks, 512 patches in the 739-byte format, from project **K** | dump files, probably written by a tool |
| **L** | MIDI log of a real UB-Xa keyboard, firmware 0.3.124, in [KnobKraft-orm](https://github.com/christofmuc/KnobKraft-orm) (issue 574) | measurement of the keyboard version |
| **K** | [UB-Xa-D-HTML-Sysex-loader](https://github.com/Kayman18/UB-Xa-D-HTML-Sysex-loader) by Kayman18, used with a UB-Xa D | independent program |
| **O** | The UB-Xa adaptation in KnobKraft-orm | independent program |
| **A** | Static analysis of a third-party UB-Xa D editor | binary |
| **E** | Electra One forum, [thread 3080](https://forum.electra.one/t/need-help-with-behringer-ub-xa-sysex/3080) | users' notes |
| **S** | MIDI 1.0, Sample/File Dump handshake and NRPN | standard |

Only facts about the protocol were taken from these, no code and no texts.

## Messages

All values are hexadecimal unless noted. Every dump message starts with
`F0 00 20 32 00 01 <model> <device> 74 07 <type>`. The model is `3A` for the UB-Xa D
(K, A) and `21` for the keyboard (B, P, L, O). The device is `7F`, meaning all.

| Message | Rest of the message | Agreed by |
| --- | --- | --- |
| Request, type 03 | `7F "BIN " <name, 16 characters> <version, 3 bytes> F7` | L, A; K without the version |
| Header, type 01 | `7F "BIN " <length, 4 × 7 bits, low part first> <name> <version> F7`; dumps of older firmware have no version | L, P; B without the version |
| Packet, type 02 | `<number> <count − 1> <1 to 128 bytes> <checksum> F7` | B, P, L, K, O, A |
| Handshake | `F0 7E <device> <kind> <packet> F7`; kind `7F` ACK, `7E` NAK, `7D` cancel, `7C` wait, `7B` end of file | S, A, K |

- The packet number counts modulo 128 (decimal). The checksum is the XOR of number, count
  byte and data.
- The end message comes as `F0 7E 00 7B 00 F7`, with device 00 although the dump uses 7F
  (B, P, L). The editor accepts any device there.
- Data is packed in groups: one byte with the high bits, then seven data bytes.

Object names: `PatchX A000` to `PatchX D127`, `Upper Patch`, `Lower Patch`,
`Current Program`, `Globals`, and more in the synth's data dump menu.

### Timing

Log L shows the header 2 ms after the request, and packets about every 7 ms without any
answer from the computer. With answers, about 31 ms per packet. The editor therefore only
listens in its first attempt and answers every packet in the second and third. It waits
2 s for each packet and asks for 200 ms of silence before a request.

## Contradictions

| Subject | Says one | Says the other | The editor |
| --- | --- | --- | --- |
| Order of the high bits | S (File Dump): bit 6 belongs to the first byte | B, P, L, K, A, E: bit 0 belongs to the first byte | bit 0; the only way that gives readable names |
| Place of the version | G: before the name | L, P: after the name | after the name; reads both with and without it |
| ACK | O sends `7E` as "ACK" | S, A, K: `7F` is ACK, `7E` is NAK | `7F`. The keyboard kept sending in O's case, so it may not care |
| First stored patch | O: A001 | B, P, K: A000 | A000 to D127 |
| Oscillator 2 level | A labels value 2 "Pulse" | M, K: 0 half, 1 full, 2 off | as M and K |
| *Current Program* | M: a pointer to the patches and the split point | A: both patches and 14 bytes, 1492 in all | shows both layers if the size fits, otherwise says what came |
| Matrix destinations | M: range up to 29, but its list goes to 38 | A: up to 42 | up to 42 |
| Matrix sources | M: up to 41 | A: up to 44 | up to 44 |

## The patch

A patch has 739 bytes on current firmware (P, L, A) and 653 on older ones (B). 16-bit
values are stored low byte first.

| Bytes (decimal) | Contents | Certainty |
| --- | --- | --- |
| 0–77 | 39 levels and times, 16 bits each | A; ranges fit P and L |
| 78–93 | Name: eight 16-bit words, first character in bits 7–13, second in bits 0–6 | B, P, L readable |
| 94–154 | Switches, choices and small numbers | A, meanings from M |
| 155–666 | Sequencer steps | A; not shown |
| 667–670 | Sequencer settings | A, M |
| 671–716 | Unknown. Probably further values of the vintage profile | not shown |
| 717–732 | Pan position of voices 1 to 16, 128 is the centre | **inferred** from P and L |
| 733–738 | Name of the vintage profile | **inferred** from P and L |

Signed values are taken as centred on 32768. The NRPN centre is 8192, so a dump value
should be about four times the NRPN value. Both are **inferred**. In the 653-byte format
the values in bytes 0–96 fit this table; the rest is shifted and not shown. Bytes without a known meaning are kept and
written back to files unchanged.

The complete field table with offsets, ranges and NRPN addresses is
[`core/fields.cpp`](../core/fields.cpp).

## NRPN

CC 99 module, CC 98 index, CC 6 high part, CC 38 low part, as M lists them. The synth
sends NRPN only after it is switched on in its menu. Coder and decoder exist and are
tested; this version neither sends NRPN nor shows received ones. Selecting an RPN ends the
NRPN selection, as S demands.

## What would settle the open points

1. The first dumps of a real UB-Xa D: upper patch, one stored patch, current program.
2. The same patch with a few parameters read off the synth's display.
3. The firmware versions, main and voice.
