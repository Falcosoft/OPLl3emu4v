// Fixed-width types used by the ESFM DLL. VS 2005 has no standard stdint.h.
// Only the legacy project adds this directory to its include search path.
#ifndef ESFM_VS2005_STDINT_H
#define ESFM_VS2005_STDINT_H

typedef signed char int8_t;
typedef unsigned char uint8_t;
typedef signed short int16_t;
typedef unsigned short uint16_t;
typedef signed int int32_t;
typedef unsigned int uint32_t;
typedef unsigned int uint_fast32_t;
#ifdef _MSC_VER
typedef signed __int64 int64_t;
typedef unsigned __int64 uint64_t;
#elif defined(__GNUC__)
// Permit testing this build path without conflicting with LP64 system types.
typedef __INT64_TYPE__ int64_t;
typedef __UINT64_TYPE__ uint64_t;
#else
#error This scoped compatibility header supports MSVC and GCC-compatible compilers.
#endif

#endif
