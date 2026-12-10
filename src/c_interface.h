#ifndef _WIN64
extern "C" { 
   long _ftol( double ); 
   long _ftol2_sse( double dblSource ) { return _ftol( dblSource ); }
}
#endif

#include <stddef.h>
#include "c_types.h"

#undef OPL3EMU_EXPORT
#define OPL3EMU_EXPORT _declspec(dllexport)

#ifdef __cplusplus
extern "C" {
#endif


/* == Context-dependent functions == */


OPL3EMU_EXPORT opl3emu_context opl3emu_create_context(void *instance_data);

OPL3EMU_EXPORT void opl3emu_free_context(opl3emu_context context);

OPL3EMU_EXPORT void opl3emu_init(opl3emu_context context, int samplerate);

OPL3EMU_EXPORT void opl3emu_writemididata(opl3emu_context context, DWORD dwdata);
	
OPL3EMU_EXPORT void opl3emu_getsample(opl3emu_context context, short *samplem, int len);

OPL3EMU_EXPORT void opl3emu_boardreset(opl3emu_context context);

OPL3EMU_EXPORT void opl3emu_playsysex(opl3emu_context context, Bit8u *bufpos, DWORD len);

OPL3EMU_EXPORT void opl3emu_setpatch_sbi(opl3emu_context context, Bit8u bankNum, Bit8u patchNum, Bit8u *buf, DWORD len);

OPL3EMU_EXPORT void opl3emu_setbank(opl3emu_context context, int banknum);

OPL3EMU_EXPORT int opl3emu_getactivevoicecount(opl3emu_context context);

OPL3EMU_EXPORT void opl3emu_setvolume(opl3emu_context context, WORD volume_atten);

OPL3EMU_EXPORT BYTE opl3emu_getpatch(opl3emu_context context, BYTE channel);


/* 0 = DOSBox OPL3, 1 = Nuked OPL3, 2 = ESFMu OPL3, 3 = Nuked CQM. Invalid IDs are rejected. */
OPL3EMU_EXPORT int opl3emu_setemulator(opl3emu_context context, int emulator);
OPL3EMU_EXPORT int opl3emu_getemulator(opl3emu_context context);
OPL3EMU_EXPORT int opl3emu_getbank(opl3emu_context context);
/* Query/copy a private uploaded bank (9728 bytes), or 0 if no upload exists. */
OPL3EMU_EXPORT int opl3emu_get_sapibank(opl3emu_context context, BYTE *data, int length);
/* NULL/0 resets the uploaded bank to OPL32OP.MID data without selecting it. */
OPL3EMU_EXPORT int opl3emu_set_sapibank(opl3emu_context context, const BYTE *data, int length);



#ifdef __cplusplus
} // extern "C"
#endif

