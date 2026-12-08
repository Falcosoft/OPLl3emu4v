// ESFMu's C sources are compiled as C++ in the VS 2005 project (/TP).
// C++ already provides bool, true and false, but VS 2005 has no stdbool.h.
#ifndef ESFM_VS2005_STDBOOL_H
#define ESFM_VS2005_STDBOOL_H
#ifndef __cplusplus
#error The VS 2005 ESFM project must compile the C sources as C++ (/TP).
#endif
#define __bool_true_false_are_defined 1
#endif
