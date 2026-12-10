# CQM equivalence and benchmark

`cqm_equivalence.cpp` loads two standalone CQM test libraries. Each must export
the normal CQM API plus the test-only `CQM_TestSize` helper. The production
DLL exports and Visual Studio project are unchanged.

Use the CQM source/header from commit
`b33f2bc56531a1fedd46b4057b55f48af67da6aa` as the reference, and the current
`src/Nuked-CQM/` as the candidate. Keep them in different directories.
For the reference include directory, extract both cqm.c and cqm.h from that
commit without applying the optimization.

Example GCC build, run from the repository root (reference files in `ref/`):

```sh
g++ -std=c++98 -O2 -x c++ -shared -fPIC -Wl,-Bsymbolic -Iref ref/cqm.c tests/cqm_test_size.cpp -o cqm-reference.so
g++ -std=c++98 -O2 -x c++ -shared -fPIC -Wl,-Bsymbolic -Isrc/Nuked-CQM src/Nuked-CQM/cqm.c tests/cqm_test_size.cpp -o cqm-candidate.so
g++ -std=c++98 -O2 tests/cqm_equivalence.cpp -ldl -o cqm-equivalence
./cqm-equivalence ./cqm-reference.so ./cqm-candidate.so 16
```

In a VS2005 compiler command prompt, build each test DLL with `/LD /TP /O2`,
the appropriate CQM include directory, `vs2005/compat`, and
`tests/cqm_test_size.cpp`. Pass `/DEF:tests/cqm_test_exports.def` to the linker
and use different `/OUT:` names. Build `tests/cqm_equivalence.cpp` as an EXE
with `/Ivs2005/compat`, and pass the two DLL paths followed by the seed count.
Match their architecture.

The test varies all 512 register addresses, direct and buffered writes, FIFO
overflow, OPL2/OPL3 and four-operator mode changes, rhythm, rates, waveforms
and envelope settings. It compares all rendered samples and the complete
original state prefix, excluding the added derived cache. Both ordinary
stream/resampler and native sample generation are exercised.

After equivalence checks, five alternating benchmark runs compare idle and
18-channel sustained rendering at 49716 Hz. The median process CPU times are
reported. Compiler/CPU differences affect the savings; these are core-only
measurements, not Windows host latency or performance guarantees.
