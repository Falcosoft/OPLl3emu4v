#include "ESFMSynth.h"
#include "embedded_banks.h"
#include <cstring>
#include <cmath>

ESFMSynth::ESFMSynth() : sample_rate(49716), phase(0), gain(1), master_volume(16383)
{
    memset(bank_data, 0, sizeof(bank_data));
    fmreset();
    SetBank(0);
}

void ESFMSynth::ResetChip()
{
    // Use the same default revision as esfm-web. The optional later-chip
    // overflow model currently clips ordinary negative samples incorrectly.
    ESFM_init(&chip);
    ESFM_write_port(&chip, 2, 0x05);
    ESFM_write_port(&chip, 3, 0x80);
    phase = 0;
    previous[0] = previous[1] = current[0] = current[1] = 0;
}

void ESFMSynth::Init(int rate)
{
    // A rate change does not recreate the synth or lose its channel programs.
    if (rate >= 8000 && rate <= 384000) sample_rate = rate;
}

bool ESFMSynth::LoadBank(const uint8_t *data, uint32_t size)
{
    if (!data || size < 512 || size > sizeof(bank_data)) return false;
    // Validate every referenced patch before replacing the current bank.
    for (unsigned i = 0; i < 256; ++i) {
        const uint32_t offset = data[i * 2] | (uint32_t(data[i * 2 + 1]) << 8);
        if (!offset) continue;
        if (offset < 512 || offset + 36 > size) return false;
        const unsigned operation = (data[offset] >> 1) & 3;
        if (operation == 3 || (operation && offset + 72 > size)) return false;
    }
    memcpy(bank_data, data, size);
    memset(bank_data + size, 0, sizeof(bank_data) - size);
    // Bank selection replaces timbres and silences old voices, but retains
    // MIDI channel programs/controllers for live comparisons of ESS banks.
    ResetChip();
    memset(voice_table, 0, sizeof(voice_table));
    gwTimer = 0;
    return true;
}

bool ESFMSynth::SetBank(int bank)
{
    if (bank == 0) return LoadBank(esfm_common_bank, sizeof(esfm_common_bank));
    if (bank == 1) return LoadBank(esfm_nt4_bank, sizeof(esfm_nt4_bank));
    return false;
}

void ESFMSynth::SetGain(float value)
{
    if (value != value) return;
    gain = value < 0 ? 0 : (value > 1 ? 1 : value);
}

void ESFMSynth::Render(int16_t *output, int frames)
{
    if (!output || frames <= 0) return;
    const double level = double(gain) * master_volume / 16383.0;
    // ESFMu generates at the chip's native rate. Keep the interpolation phase
    // across calls, including one-frame calls at MIDI event boundaries.
    const double step = 49716.0 / sample_rate;
    for (int i = 0; i < frames; ++i) {
        phase += step;
        while (phase >= 1.0) {
            previous[0] = current[0]; previous[1] = current[1];
            ESFM_generate(&chip, current);
            phase -= 1.0;
        }
        for (int c = 0; c < 2; ++c) {
            double value = (previous[c] + (current[c] - previous[c]) * phase) * level;
            if (value > 32767) value = 32767;
            if (value < -32768) value = -32768;
            output[i * 2 + c] = int16_t(value);
        }
    }
}

int ESFMSynth::GetPatch(uint8_t channel) const
{
    if (channel >= 16) return -1;
    return channel == 9 ? 128 : program_table[channel];
}

int ESFMSynth::GetActiveVoiceCount() const
{
    int count = 0;
    for (int i = 0; i < 18; ++i) if (voice_table[i].flags1 & 1) ++count;
    return count;
}

void ESFMSynth::PlaySysex(const uint8_t *data, uint32_t size)
{
    if (!data || size < 2 || data[0] != 0xf0 || data[size - 1] != 0xf7) return;
    // Universal GM / GM2 reset. All modes use the ESS GM instrument mapping.
    bool reset = size == 6 && data[1] == 0x7e && data[3] == 9 &&
                 (data[4] == 1 || data[4] == 3);
    // Roland GS / SC-88 resets and Yamaha XG reset are accepted as GM resets.
    if (size == 11 && data[1] == 0x41 && data[3] == 0x42 && data[4] == 0x12) {
        if (data[5] == 0x40 && data[6] == 0 && data[7] == 0x7f && data[8] == 0 && data[9] == 0x41) reset = true;
        if (data[5] == 0 && data[6] == 0 && data[7] == 0x7f && data[8] == 0 && data[9] == 1) reset = true;
    }
    if (size == 9 && data[1] == 0x43 && (data[2] & 0xf0) == 0x10 &&
        data[3] == 0x4c && data[4] == 0 && data[5] == 0 && data[6] == 0x7e && data[7] == 0) reset = true;
    if (reset) {
        master_volume = 16383;
        fmreset();
    } else if (size == 8 && data[1] == 0x7f && data[3] == 4 && data[4] == 1 &&
               data[5] < 128 && data[6] < 128) {
        master_volume = uint16_t(data[5]) | (uint16_t(data[6]) << 7);
    }
}
