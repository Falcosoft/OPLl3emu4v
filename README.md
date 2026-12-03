# ESFM GM VSTi synthesis library

The `esfm-gm-vsti` branch builds **esfm4v.dll**, the separate native-ESFM MIDI
backend for Falcosoft ESFM GM VSTi. The old OPL3 code remains under `src/` for
reference and is not included in this build. Its documentation is in
[README-OPL3.md](README-OPL3.md).

## ESS banks

ESS Common and NT4 are embedded in esfm4v.dll from the files in `esfm_banks/`.
CMake generates the byte arrays from those files; builds and tests require no
bank downloads or additional runtime bank files. New contexts select Common.
`esfm_set_bank(context, 0)` selects Common and index 1 selects NT4.

The memory-bank API `esfm_load_bank` remains available for compatible custom
banks. The VSTi uses it for the optional `Custom.bin` beside the plugin.
Replacing the files in `esfm_banks/` and rebuilding changes the embedded banks.

## Building

### Visual Studio 2005

Open **[esfm4v_vs2005.sln](esfm4v_vs2005.sln)** and build the solution with
`Release | Win32` or `Release | x64`. The x64 option requires the VS 2005
x64 compiler/tools to be installed. Output DLLs are:

* `vs2005/Win32/Release/esfm4v.dll`
* `vs2005/x64/Release/esfm4v.dll`

Debug configurations are included too. Both DLL configurations use the static
CRT. No CMake, Python or external bank-generation program is required.
The solution first builds its own Win32 `esfm_bankgen` host tool, then generates
the embedded bank header from the two files in `esfm_banks/`. The helper stays
Win32 even when the DLL is x64; build the whole solution to honor that dependency.
Changing either bank regenerates the header on the next build.

See [vs2005/README.md](vs2005/README.md) for command-line builds and compatibility
details. The historical `opl3emu_sol.sln` still builds the original OPL3 DLL.

### Modern Visual Studio / CMake

With Visual Studio 2019 (16.11 or later) or 2022 and CMake installed:

```bat
cmake -S . -B build32 -G "Visual Studio 16 2019" -A Win32
cmake --build build32 --config Release
ctest --test-dir build32 -C Release --output-on-failure
cmake -S . -B build64 -G "Visual Studio 16 2019" -A x64
cmake --build build64 --config Release
ctest --test-dir build64 -C Release --output-on-failure
```

Use the Visual Studio 17 2022 generator if building with VS2022. The DLL uses
the static MSVC runtime. No AVX requirement is introduced. Copy the matching
`build32/Release/esfm4v.dll` or `build64/Release/esfm4v.dll` beside ESFMVsti.dll.
GitHub Actions also builds and tests both architectures and uploads the DLLs.

Portable build/test on Linux:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

## Behavior

* Sixteen MIDI channels, GM percussion on channel 10 by default.
* GM/GS/SC-88/XG/GM2 resets select the corresponding channel-routing mode.
  GS rhythm-part SysEx can assign/remove multiple drum channels; XG bank MSB
  127 adds drum channels (channel 10 keeps its designation on other MSBs), and
  GM2 MSB 120 selects drums while other MSBs restore a melodic channel.
  These rules follow Falcosoft OPL3EMU4V. Every drum channel uses the selected
  ESS bank's single percussion map; no extra GS/XG drum kits are synthesized.
  Drum Program Changes are ignored. `esfm_get_patch` returns 128 for any current
  drum channel and its melodic program otherwise.
* ESS Common and NT4 driver banks embedded in the DLL, with an additional
  memory-bank API for loading compatible custom instruments.
* Original driver-style native register programming, velocity response,
  voice allocation, layered patches, sustain and pitch bend.
* Signed operator fine tuning follows the original NATV.C driver reconstruction.
  Version 1.0.3 fixes an inherited esfm-web unsigned-byte conversion that caused
  excessive detuning/beating in instruments including GM piano 0, even at CC1=0.
* Optional CC1 software pitch vibrato via `esfm_enable_modulation(context, 1)`.
  Disabled by default to retain the native ESS driver's controller behavior.
  Matches OPL3EMU4V's approximately 6.2 Hz LFO and up to +/-50 cents at CC1=127,
  while preserving operator tuning and excluding fixed-frequency operators.
  Pitch updates run every 128 native samples (about 388 Hz), not per sample;
  host render calls remain block-based and no render-time allocation is added.
  Zero CC1 skips vibrato calculations. CC1 is remembered while disabled;
  CC121 and MIDI resets clear its value but retain the enable preference.
* Independent bank, MIDI, chip, volume and resampling state per context.
* Version 1.0.5 preserves fast-buffered key-on and key-off edges that arrive
  before the next chip sample. This fixes silent zero-tick drum hits, such as
  those in BOSTON.MID, without ignoring Note Off or extending all drum notes.
  Opposite key writes to the same register are separated by one native chip
  cycle (about 20 microseconds); ordinary block rendering is unchanged.
* Chip rendering at 49716 Hz, with continuous linear resampling to host rates
  from 8000 through 384000 Hz. No allocation inside the audio renderer.
* Bank changes silence current voices and retain channel programs/controllers.
  Sample-rate changes retain both voices and MIDI state.
* Hard reset clears programs/controllers/voices and restores GM master volume.
  Plugin gain and selected MIDI mode are retained; only channel 10 is designated
  as drums afterward. System-reset SysEx also selects the requested MIDI mode.
* GM/GM2, GS/SC-88 and XG resets are accepted; all use the ESS GM mapping.
  This is not a full GS/XG/GM2 implementation. Unsupported controllers and
  SysEx are ignored, as appropriate for this driver-style GM backend.
* Universal master volume uses all 14 bits, independently of plugin gain.
* CC120 immediately gates off the channel's active, sustained and releasing
  voices; other channels and their controllers continue unchanged. CC123 and
  the original new-note-only channel pan behavior remain as in the ESS port.
* Voice stealing explicitly compares modulo-16-bit ages, matching the original
  NT4 binary's unsigned SI subtraction across timer rollover.
* RPN 0 Data Entry MSB accepts all 0..127 semitone values. The native lookup path
  is retained through 24 semitones; larger ranges use a cached frequency ratio,
  with saturation only at the ESFM FNUM/block frequency limits. Cents, Data
  Increment/Decrement and other RPN behaviors retain the existing limitations.
  Range changes retain the driver's deferred pitch-refresh behavior.

`esfm/esfm4v.h` defines the cdecl API (version 1.0.5). Functions accepting a
context must be serialized by the caller for that context. Different contexts
may render concurrently. ESFMu contains internal pointers, so contexts must
never be copied as raw memory.

## Reference and scope

ESFMu uses the same default clipping revision as esfm-web. The optional
later-chip overflow mode in this ESFMu revision maps normal negative samples
to positive clipping, so it is deliberately not selected here. The original
ESFMu code has only a portable 64-bit literal spelling change for VS 2005;
its synthesis algorithms are unchanged.

Tests compare both embedded banks against their original binary files and
exercise compatible custom-bank loading, all 128 melodic programs, drum notes,
sustain, stealing, controller/bend limits, context isolation, malformed bank
rejection, SysEx reset/volume, optional vibrato depth, pitch restoration and
fixed-frequency protection, and exact equivalence between whole-buffer and
one-frame rendering at several rates. Hardware listening comparisons are
still needed before claiming exact reproduction of any particular ESS driver.

See [THIRD_PARTY.md](THIRD_PARTY.md) for source provenance and notices.
