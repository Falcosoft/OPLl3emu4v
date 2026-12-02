#ifndef ESFM4V_H
#define ESFM4V_H
#include <stdint.h>
#ifdef _WIN32
#ifdef ESFM4V_BUILD
#define ESFM4V_API __declspec(dllexport)
#else
#define ESFM4V_API __declspec(dllimport)
#endif
#define ESFM4V_CALL __cdecl
#else
#define ESFM4V_API __attribute__((visibility("default")))
#define ESFM4V_CALL
#endif
#ifdef __cplusplus
extern "C" {
#endif
typedef void *esfm_context;
ESFM4V_API uint32_t ESFM4V_CALL esfm_get_version(void);
ESFM4V_API esfm_context ESFM4V_CALL esfm_create_context(void);
ESFM4V_API void ESFM4V_CALL esfm_free_context(esfm_context ctx);
ESFM4V_API void ESFM4V_CALL esfm_init(esfm_context ctx, int sample_rate);
ESFM4V_API void ESFM4V_CALL esfm_write_midi(esfm_context ctx, uint32_t message);
ESFM4V_API void ESFM4V_CALL esfm_render(esfm_context ctx, int16_t *output, int frames);
ESFM4V_API void ESFM4V_CALL esfm_reset(esfm_context ctx);
ESFM4V_API void ESFM4V_CALL esfm_play_sysex(esfm_context ctx, const uint8_t *data, uint32_t size);
ESFM4V_API int ESFM4V_CALL esfm_load_bank(esfm_context ctx, const uint8_t *data, uint32_t size);
// Built-in bank indices: 0 = ESS Common, 1 = ESS NT4. Other indices fail.
ESFM4V_API int ESFM4V_CALL esfm_set_bank(esfm_context ctx, int bank);
ESFM4V_API int ESFM4V_CALL esfm_get_patch(esfm_context ctx, uint8_t channel);
ESFM4V_API int ESFM4V_CALL esfm_get_active_voices(esfm_context ctx);
ESFM4V_API void ESFM4V_CALL esfm_set_gain(esfm_context ctx, float gain);
// Optional software CC1 pitch vibrato. Disabled by default; MIDI resets clear
// controller values but preserve this setting. Pass 0 to disable, 1 to enable.
ESFM4V_API void ESFM4V_CALL esfm_enable_modulation(esfm_context ctx, int enabled);
#ifdef __cplusplus
}
#endif
#endif
