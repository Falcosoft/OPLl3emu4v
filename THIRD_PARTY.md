# ESFMu provenance

`src/ESFMu/` contains ESFMu by Kagamiin~ and contributors, based on Nuked OPL3
by Nuke.YKT: https://github.com/Kagamiin/ESFMu

The starting revision is `f0407fda2f355ae31995063bc57620e106a6911a`. These files
are copied from Falcosoft's tested native ESFM branch at
`becd38db1084aa146afe46470f63e2012c16a419`, including its caching optimizations,
VS2005-compatible 64-bit constant, operator inlining and buffered key-edge fix.
This OPL3 backend uses the core's OPL-compatible mode and does not include the
native ESS MIDI driver or its instrument banks.

ESFMu's LGPL-2.1-or-later license and original contributor acknowledgements are
preserved in that directory. The pre-existing DOSBox, Nuked OPL3, Microsoft
MIDI driver and patch sources retain their existing license notices.

## Voyetra Super SAPI data

The new SuperSapi.cpp is a local implementation of bank decoding and playback.
SuperSapiData.h contains instrument data from the user-supplied SAPI!OPL.DRV
(Voyetra Super Sapi FM driver), SHA256:
`62eff983214ff24aba5107232073114a4731ff37fb62bb685b7a12143a56fc69`.
Credit for the original driver/bank belongs to Voyetra; the supplied archive
does not identify the individual instrument designers. This bank data is not
represented as ESFMu-authored or as covered by ESFMu's LGPL license.

The decoded OPL34OP.MID melodic records, converted using the driver's own
CS:1C56 conversion and DS:2080/208E/209C tables, match all 128 packed 26-byte
records at driver file offset 0x3E4C (3328 bytes). The table SHA256 is
`32cbe88e82bae1cf25673b76fccaeb9d9e380a3076fa175fea7e027010be6380`.
The canonical 76-byte records retain the original names and modulation fields.
Percussion patches, pitch/mapping tables, six shared rhythm-operator settings
and the software-LFO depth lookup table are from the same supplied driver's data segment.
The driver requests its periodic 10 ms multimedia timer at CS:0646.

The initial/reset upload bank contains all 128 canonical 76-byte records
decoded from the supplied OPL32OP.MID, with high nibble before low nibble
in each instrument-download packet. The decoded 9728-byte bank SHA256 is
`d0ae27f0740ba9be13b87278ff2f499c510b2f68d811d75806477f27eec6e451`.
This is the original two-operator set, not a modified copy of the four-operator
factory set. Both use the same fixed driver percussion tables.

The original driver executable and MIDI files are not included in this repository.

Modulation-field interpretation is verified against the driver instructions:
CS:0BDA loads the depth lookup using packed byte 23; CS:0BE6 copies bytes 24/25
as the phase increment. CS:1329..133E scales signed layer detuning at 2 cents
per unit. These fields must not be interchanged: that produces large slow pitch
sweeps on programs including Percussive Organ, Rock Organ and Slap Bass.

Volume interpretation follows CS:0C64..0C7D: halve CC7 and velocity separately,
then add them (the maximum is 126). CS:19F6..1A41 reads both operator velocity
flags from the carrier and can replace this combined value with 127. CS:1783
maps it to the operator TL. The plugin interprets these flags as velocity-only
bypasses: a flagged operator uses effective velocity 127, then adds half CC7
as usual. This preserves the patch-defined velocity behavior while allowing
CC7 to affect every operator. Modulator-only flags do not disable the
carrier's velocity response, as in the bass and cello patches. The original
instrument data and other flags are retained. Expression and master attenuation
are applied afterward. The half-sum curve still has non-muting CC7=0 behavior;
use expression, master volume or All Sound Off to silence it.

Percussion pitch conversion distinguishes the driver's internal notes (MIDI
minus 12) from MIDI note numbers. Rhythm-channel seeds 31/24 therefore resolve
to MIDI 43/36. The separate melodic-percussion table already contains MIDI
pitches, including 96/99 for Short/Long Whistle; an internal-note limit of 95
must not be applied directly to these MIDI values.

## Nuked CQM provenance

`src/Nuked-CQM/` contains Nuked CQM by Nuke.YKT (copyright 2026),
upstream version 0.9 beta: https://github.com/nukeykt/Nuked-CQM

Pinned revision: `2c5932071ca1c13ebc7f419a247be1c7ac45da10`
("fix waveform select masking"). Local changes to cqm.c/cqm.h cache decoded
register-dependent values, precompute fixed slot and envelope-step mappings,
and use exact fixed-envelope paths for sustain/release-at-zero. The original
48-slot state progression, integer output, noise timing and pipeline order are
retained. Cache state is per chip and register writes invalidate it before the
next generated sample.
The original LGPL-2.1-or-later license and contributor acknowledgements
are preserved alongside them. The scoped VS2005 stdint.h adds uint_fast32_t
for its stream loop; the VS2005 project compiles cqm.c as C++.

This backend emulates Creative Quadratic Modulation using the existing
OPL3 MIDI engine and banks. It does not include Creative driver binaries
or any additional proprietary instrument data.
