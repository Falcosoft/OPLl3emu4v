// Test DLL helper only; this is not part of opl3emu4v.dll.
#include "cqm.h"
#include <stddef.h>
extern "C" size_t CQM_TestSize(void) { return sizeof(cqm_t); }
