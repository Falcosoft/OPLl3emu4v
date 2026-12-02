#include "ESFMSynth.h"
#include "embedded_banks.h"
#include <cstring>
#include <cmath>

ESFMSynth::ESFMSynth() : sample_rate(49716), phase(0), gain(1), master_volume(16383),
    modulation_enabled(false), native_samples(0), midi_mode(MIDI_GM)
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
    native_samples = 0;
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

double ESFMSynth::ModulationScale(const voiceStruct &voice) const
{
    if (!modulation_enabled || !mod_wheel[voice.bChannel]) return 1.0;
    // Match OPL3EMU4V's actual LFO formula: an 8000-native-sample period
    // (6.2145 Hz), with CC1 * 32 / 8192 semitones of peak pitch deviation.
    // Each new voice starts at zero phase; both layers of a note stay in sync.
    const uint64_t age = native_samples - voice.start_sample;
    const double angle = double(age % 8000) * (6.2831853071795864769 / 8000.0);
    const double lfo = std::floor(0.5 + mod_wheel[voice.bChannel] * 32.0 * std::sin(angle));
    if (lfo == 0) return 1.0;
    return std::pow(2.0, lfo / (8192.0 * 12.0));
}

void ESFMSynth::UpdateBendScale(uint8_t channel)
{
    // Computed only on a bend/range MIDI message, never per operator/sample.
    int bend = giBend[channel];
    if (bend >= 0x3f80) bend = 0x4000; // Original ESS upper-end convention.
    wide_bend_scale[channel] = gbChanBendRange[channel] > 24 ?
        std::pow(2.0, gbChanBendRange[channel] * (bend - 8192) / (8192.0 * 12.0)) : 1.0;
}

uint16_t ESFMSynth::PitchRegisters(uint16_t detune, uint8_t block, uint8_t channel, double modulation)
{
    if (gbChanBendRange[channel] <= 24 || giBend[channel] == 0x2000) {
        // Keep the original table/rounding/register behavior in its valid range.
        uint32_t pitch = NATV_CalcBend(detune, giBend[channel], gbChanBendRange[channel]);
        if (modulation != 1.0) pitch = uint32_t(std::floor(pitch * modulation + 0.5));
        return uint16_t(MidiCalcFAndB(pitch, block));
    }
    // Preserve fractional FNUMs until the target block is chosen. This avoids
    // both table overreads on wide bends and premature zero-frequency rounding.
    double pitch = double(detune) * (1u << block) * wide_bend_scale[channel] * modulation;
    unsigned target_block = 0;
    while (pitch >= 1023.5 && target_block < 7) {
        pitch *= 0.5;
        ++target_block;
    }
    if (pitch < 1.0) pitch = 1.0;
    if (pitch > 1023.0) pitch = 1023.0;
    return uint16_t((target_block << 10) | uint16_t(std::floor(pitch + 0.5)));
}

void ESFMSynth::UpdateVoicePitch(int index)
{
    const voiceStruct &voice = voice_table[index];
    const double scale = ModulationScale(voice);
    for (unsigned op = 0; op < 4; ++op) {
        // Keep the ESS patch's fixed-pitch operators (e.g. drum components).
        if (voice.bPatch & (0x10 << op)) continue;
        const uint16_t fnum = PitchRegisters(voice.detune[op], (voice.reg5[op] >> 2) & 7, voice.bChannel, scale);
        const uint16_t reg = uint16_t(index * 32 + op * 8);
        ESFM_write_reg_buffered_fast(&chip, reg + 5, uint8_t((fnum >> 8) | (voice.reg5[op] & 0xe0)));
        ESFM_write_reg_buffered_fast(&chip, reg + 4, uint8_t(fnum));
    }
}

void ESFMSynth::RefreshModulation(uint8_t channel)
{
    // Include release tails so CC1=0 / disabling the option cannot leave an
    // old voice at its last vibrato pitch. Never retrigger an envelope/key-on.
    for (int i = 0; i < 18; ++i)
        if (voice_table[i].flags1 && voice_table[i].bChannel == channel) UpdateVoicePitch(i);
}

void ESFMSynth::UpdateModulation()
{
    for (int i = 0; i < 18; ++i)
        if (voice_table[i].flags1 && mod_wheel[voice_table[i].bChannel]) UpdateVoicePitch(i);
}

void ESFMSynth::EnableModulation(bool enabled)
{
    if (modulation_enabled == enabled) return;
    modulation_enabled = enabled;
    for (int channel = 0; channel < 16; ++channel)
        if (mod_wheel[channel]) RefreshModulation(uint8_t(channel));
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
            // A fixed native-clock interval keeps timing independent of host
            // sample rate, buffer size, and MIDI-event render fragmentation.
            // 388.4 control updates/second; never calculate vibrato per sample.
            if (modulation_enabled && (native_samples & 127) == 0) UpdateModulation();
            ESFM_generate(&chip, current);
            ++native_samples;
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
    return IsDrumChannel(channel) ? 128 : program_table[channel];
}

bool ESFMSynth::IsDrumChannel(uint8_t channel) const
{
    return (drum_channels & (1u << channel)) != 0;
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
    // Mode/channel routing follows Falcosoft OPL3EMU4V. All modes still use
    // the selected ESS bank's single GM melodic/percussion instrument set.
    MidiMode mode = midi_mode;
    bool reset = size == 6 && data[1] == 0x7e && data[3] == 9 &&
                 (data[4] == 1 || data[4] == 3);
    if (reset) mode = data[4] == 3 ? MIDI_GM2 : MIDI_GM;
    // Roland GS / SC-88 resets and Yamaha XG reset are accepted as GM resets.
    if (size == 11 && data[1] == 0x41 && data[3] == 0x42 && data[4] == 0x12) {
        if ((data[5] == 0x40 && data[6] == 0 && data[7] == 0x7f && data[8] == 0 && data[9] == 0x41) ||
            (data[5] == 0 && data[6] == 0 && data[7] == 0x7f && data[8] == 0 && data[9] == 1)) {
            reset = true;
            mode = MIDI_GS;
        } else if (data[5] == 0x40 && (data[6] & 0xf0) == 0x10 && data[7] == 0x15 &&
                   data[8] < 128 && data[9] < 128 &&
                   ((data[5] + data[6] + data[7] + data[8] + data[9]) & 127) == 0) {
            // GS part order is 10,1..9,11..16, not straight MIDI channel order.
            const unsigned part = data[6] & 15;
            const unsigned channel = part == 0 ? 9 : (part <= 9 ? part - 1 : part);
            if (data[8]) drum_channels |= uint16_t(1u << channel);
            else drum_channels &= uint16_t(~(1u << channel));
        }
    }
    if (size == 9 && data[1] == 0x43 && (data[2] & 0xf0) == 0x10 &&
        data[3] == 0x4c && data[4] == 0 && data[5] == 0 && data[6] == 0x7e && data[7] == 0) {
        reset = true;
        mode = MIDI_XG;
    }
    if (reset) {
        fmreset();
        midi_mode = mode;
    } else if (size == 8 && data[1] == 0x7f && data[3] == 4 && data[4] == 1 &&
               data[5] < 128 && data[6] < 128) {
        master_volume = uint16_t(data[5]) | (uint16_t(data[6]) << 7);
    }
}
