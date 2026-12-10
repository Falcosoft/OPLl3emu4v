#include "esfm4v.h"
#include "ESFMSynth.h"
#include <new>
#include <cstdlib>
#include <cstring>

extern "C" {
uint32_t ESFM4V_CALL esfm_get_version() { return 0x00010005; }
esfm_context ESFM4V_CALL esfm_create_context() {
    // Keep allocation in the C runtime; older system CRTs have no nothrow new.
    void *memory = std::malloc(sizeof(ESFMSynth));
    return memory ? new(memory) ESFMSynth : 0;
}
void ESFM4V_CALL esfm_free_context(esfm_context c) {
    if (!c) return;
    static_cast<ESFMSynth *>(c)->~ESFMSynth();
    std::free(c);
}
void ESFM4V_CALL esfm_init(esfm_context c, int rate) { if (c) static_cast<ESFMSynth *>(c)->Init(rate); }
void ESFM4V_CALL esfm_write_midi(esfm_context c, uint32_t msg) { if (c) static_cast<ESFMSynth *>(c)->MidiMessage(msg); }
void ESFM4V_CALL esfm_render(esfm_context c, int16_t *output, int frames) {
    if (c) static_cast<ESFMSynth *>(c)->Render(output, frames);
    else if (output && frames > 0) memset(output, 0, size_t(frames) * 2 * sizeof(*output));
}
void ESFM4V_CALL esfm_reset(esfm_context c) { if (c) static_cast<ESFMSynth *>(c)->fmreset(); }
void ESFM4V_CALL esfm_play_sysex(esfm_context c, const uint8_t *p, uint32_t n) { if (c) static_cast<ESFMSynth *>(c)->PlaySysex(p, n); }
int ESFM4V_CALL esfm_load_bank(esfm_context c, const uint8_t *p, uint32_t n) { return c && static_cast<ESFMSynth *>(c)->LoadBank(p, n); }
int ESFM4V_CALL esfm_set_bank(esfm_context c, int bank) { return c && static_cast<ESFMSynth *>(c)->SetBank(bank); }
int ESFM4V_CALL esfm_get_patch(esfm_context c, uint8_t ch) { return c ? static_cast<ESFMSynth *>(c)->GetPatch(ch) : -1; }
int ESFM4V_CALL esfm_get_active_voices(esfm_context c) { return c ? static_cast<ESFMSynth *>(c)->GetActiveVoiceCount() : 0; }
void ESFM4V_CALL esfm_set_gain(esfm_context c, float gain) { if (c) static_cast<ESFMSynth *>(c)->SetGain(gain); }
void ESFM4V_CALL esfm_enable_modulation(esfm_context c, int enabled) { if (c) static_cast<ESFMSynth *>(c)->EnableModulation(enabled != 0); }
}
