# Nuked CQM

By Nuke.YKT, version 0.9 beta, LGPL 2.1 or later.
Upstream: https://github.com/nukeykt/Nuked-CQM
Revision: 2c5932071ca1c13ebc7f419a247be1c7ac45da10

The original license and acknowledgements are retained. Local changes cache
register-derived pitch, attenuation, routing and envelope parameters, and
precompute fixed slot/envelope-step mappings. Release-at-zero and sustain
updates use exact fixed-level paths, retaining key-edge transitions.

All 48 operator-slot states, arithmetic rounding, noise and pipeline order are
retained. A register write invalidates the cache; rebuilding occurs before the
next native sample, at the same visibility boundary as the reference. The
cache is per chip and adds no rendering allocation or global initialization.
OPLSynth supplies a fixed generation rate of 49716 Hz and the host output
sample rate to CQM_Reset. Each context owns its chip and resampler state.
Runtime register writes use a fast FIFO in OPLSynth: writes share the current
native timestamp, with opposite melodic/rhythm key edges separated by one
sample. This avoids reset/controller queue latency while preserving zero-tick
notes. Reset/register restoration is immediate.

The original VS2005 solution compiles cqm.c as C++, with the existing scoped
stdint.h compatibility header extended to define uint_fast32_t.
