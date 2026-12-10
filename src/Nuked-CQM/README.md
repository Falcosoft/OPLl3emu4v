# Nuked CQM

By Nuke.YKT, version 0.9 beta, LGPL 2.1 or later.
Upstream: https://github.com/nukeykt/Nuked-CQM
Revision: 2c5932071ca1c13ebc7f419a247be1c7ac45da10

The upstream cqm.c, cqm.h and LICENSE are included without modification.
OPLSynth supplies a fixed generation rate of 49716 Hz and the host output
sample rate to CQM_Reset. Each context owns its chip and resampler state.
Runtime register writes use a fast FIFO in OPLSynth: writes share the current
native timestamp, with opposite melodic/rhythm key edges separated by one
sample. This avoids reset/controller queue latency while preserving zero-tick
notes. Reset/register restoration is immediate.

The original VS2005 solution compiles cqm.c as C++, with the existing scoped
stdint.h compatibility header extended to define uint_fast32_t.
