// VC8's x86 floating-point conversions use these compiler helpers. The
// system MSVCRT import library supplies the older _ftol entry point instead.
// Both ABIs take the value in x87 ST(0) and return the integer in EDX:EAX.
#if defined(ESFM_SYSTEM_MSVCRT) && defined(_MSC_VER) && defined(_M_IX86)
extern "C" {
__int64 __cdecl _ftol();

__declspec(naked) __int64 __cdecl _ftol2() {
    __asm jmp _ftol
}

__declspec(naked) __int64 __cdecl _ftol2_sse() {
    __asm jmp _ftol
}
}
#endif
