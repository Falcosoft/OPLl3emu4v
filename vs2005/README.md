# Visual Studio 2005 build

Open `esfm4v_vs2005.sln` in the repository root and use **Build Solution**.
The solution contains the ESFM DLL and its small bank-header generator.
Debug/Release and Win32/x64 DLL configurations are included. Install the
VS 2005 x64 compiler/tools before choosing an x64 configuration.

From a Visual Studio 2005 command prompt in the repository root:

```bat
devenv esfm4v_vs2005.sln /Build "Release|Win32"
devenv esfm4v_vs2005.sln /Build "Release|x64"
```

The DLLs appear in `vs2005\Win32\Release` and `vs2005\x64\Release` respectively.
Copy the one matching your ESFMVsti.dll beside the plugin. The exported cdecl
API is the same as the CMake build (1.0.5). Use the matching updated ESFM plugin
for drum-aware transpose and channel displays.
Release DLLs use the system `msvcrt.dll`, through the architecture-specific
`x86/msvcrt.lib` or `x64/msvcrt.lib` copied unchanged from the `opl3-cqm`
branch (commit `c9720c6b08bb20ed920607e594b6cf9e34eb5211`). `/MD` alone
would select the VS 2005 runtime; the supplied libraries and their search
directories select the system runtime instead. No VC8 redistributable is
required by these Release DLLs.
Debug DLLs retain the static debug CRT (/MTd). The bank generator retains its
static CRT in both configurations; it is only a build tool. Modern CMake
builds keep their existing runtime selection.

## Compatibility choices

* All five DLL sources, including the two upstream `.c` files, are compiled
  as C++ (/TP), allowing C99-style declarations with the VS 2005 compiler.
* `compat/stdint.h` supplies the eight fixed-width integer types used by the
  DLL, with `__int64` for the 64-bit types. It is a scoped compatibility header,
  not a complete C99 stdint implementation for general use.
* `compat/stdbool.h` uses the C++ built-in boolean type. These two compatibility
  headers are included only by the legacy project; modern CMake builds keep
  their standard platform headers.
* The envelope timer's 64-bit constant uses an explicit `uint64_t` cast.
  No synthesis behavior, chip layout, native rate or modulation timing changes.
* Context allocation uses `malloc`, placement construction, explicit destruction
  and `free`, preserving a null result on allocation failure without depending
  on the C++ runtime's `std::nothrow` allocation overload.
* The Release DLL configurations disable C++ exception handling and buffer
  security checks, avoiding VC8-specific runtime helpers. The synth has no
  throwing allocation or C++ exception handling. `msvcrt_compat.cpp` supplies
  the two VC8 x86 floating-to-integer helper names by forwarding to the system
  CRT's `_ftol`, preserving its x87 input and EDX:EAX result convention.
  The helper is active only for the VS 2005 system-CRT x86 configuration.
* The solution maps the `esfm_bankgen` project to **Win32** for every DLL
  configuration. This lets the tool run on a 32-bit build host as well.
  The DLL's bank custom-build rule depends on both bank files and the tool;
  it writes `vs2005/generated/embedded_banks.h` before compiling the DLL.
  Build the solution rather than the DLL project alone on a fresh checkout.
* The generator uses only C++98 and the CRT. No CMake, Python, downloaded
  dependencies or separate stock bank files are needed to build/use the DLL.
* The existing C++11 test executable remains in the modern CMake build; it is
  not required to produce the legacy DLL.

The legacy compilation path is also checked with a C++98 compiler and the
same functional suite. Actual VS 2005 IDE/compiler verification still needs
that toolchain; the modern Windows builds do not prove VC8 compatibility.
