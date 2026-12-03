# Source provenance

* **ESFMu**, Kagamiin and contributors, based on Nuked OPL3:
  https://github.com/Kagamiin/ESFMu
  Vendored from commit `f0407fda2f355ae31995063bc57620e106a6911a`.
  Sources in `esfm/ESFMu/` retain upstream notices. A single `1llu` constant
  in `esfm.c` is expressed as `(uint64_t)1` for VS 2005 compatibility, and the
  operator generator uses the existing force-inline macro. The fast write
  buffer additionally preserves same-cycle key-on followed by key-off, so
  zero-tick notes reach the envelope rather than disappearing. Upstream's
  existing key-off/key-on retrigger separation is retained.
  Licensed LGPL 2.1 or later;
  the upstream license and acknowledgements accompany the sources.
* **NATV.C**, leecher1337, with the esfm-web adaptation by dj.tuBIG/MaliceX:
  https://github.com/djtuBIG-MaliceX/esfm-web
  https://github.com/leecher1337/esfmbank
  Based on esfm-web commit `22f58c490a258193da3414a21cdcec1ced548f24`.
  `esfm/natv.cpp` retains the upstream copyright notice and has been adapted
  to class-owned state. Changes include complete reset, safe volume/bend
  table bounds, distinct allocation for required two-voice patches, and
  updating existing notes when controllers are reset, and optional CC1 pitch
  vibrato modeled on Falcosoft OPL3EMU4V.
  Operator fine tuning restores the signed-byte read in leecher1337's original
  `src/essplaymid/NATV.C`; esfm-web's unsigned read caused excessive detuning.
  Voice-age comparison explicitly restores the modulo-16-bit subtraction used
  by the original NT4 AUDDRIVE.DLL assembly, unlike the reconstructed C code.
  Further adaptations include immediate CC120 gating, safe full-range pitch
  sensitivity, and GM/GS/XG/GM2 drum-channel routing from Falcosoft OPL3EMU4V.
* **ESS banks** `bnk_common.bin` and `bnk_NT4.bin`: reference files available from
  the same esfm-web commit, originally extracted from ESS drivers. ESS retains
  the rights to its bank data. The repository owner supplied these files in
  `esfm_banks/` and authorized their inclusion in the DLL. CMake embeds their
  exact bytes; the files also serve as the reference data for tests.

The NATV port's upstream files carry All Rights Reserved notices and its
repository supplies no standalone license grant. The ESFMu LGPL license
must not be treated as a license for that driver-derived code or ESS bank data.
These notices describe provenance, not a new license grant for third-party work.

The historical OPL3 sources retain their original LGPL/MS-LPL notices;
see README-OPL3.md, COPYING.LESSER.txt and MS-LPL.txt.
