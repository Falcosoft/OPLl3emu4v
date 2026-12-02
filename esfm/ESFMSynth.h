#ifndef ESFM_SYNTH_H
#define ESFM_SYNTH_H

#include <stdint.h>
#include "ESFMu/esfm.h"

// The MIDI engine follows leecher1337's reverse-engineered ESS driver port.
// All mutable MIDI, bank, resampling and chip state belongs to this object.
class ESFMSynth {
public:
    ESFMSynth();
    void Init(int sample_rate);
    void MidiMessage(uint32_t message);
    void fmreset();
    void Render(int16_t *output, int frames);
    void PlaySysex(const uint8_t *data, uint32_t size);
    bool LoadBank(const uint8_t *data, uint32_t size);
    bool SetBank(int bank);
    int GetPatch(uint8_t channel) const;
    int GetActiveVoiceCount() const;
    void SetGain(float value);
    void EnableModulation(bool enabled);

private:
    friend struct ESFMTestAccess;
    ESFMSynth(const ESFMSynth &);
    ESFMSynth &operator=(const ESFMSynth &);
    struct voiceStruct {
        uint8_t flags1;
        uint16_t wTime;
        uint8_t bChannel, bNote, bVelocity;
        uint16_t detune[4];
        uint8_t bPatch, reg5[4], reg1[4];
        uint64_t start_sample;
    };
    esfm_chip chip;
    uint8_t bank_data[65536];
    uint8_t pan_mask[16], gbVelLevel[16], gbChanAtten[16];
    short giBend[16];
    uint8_t hold_table[16], gbChanVolume[16], program_table[16];
    uint8_t gbChanExpr[16], gbChanBendRange[16], note_offs[16];
    voiceStruct voice_table[18];
    uint16_t gwTimer;
    uint32_t voice1, voice2;
    int sample_rate;
    double phase;
    int16_t previous[2], current[2];
    float gain;
    uint16_t master_volume;
    bool modulation_enabled;
    uint8_t mod_wheel[16];
    uint64_t native_samples;
    enum MidiMode { MIDI_GM, MIDI_GS, MIDI_XG, MIDI_GM2 };
    MidiMode midi_mode;
    uint16_t drum_channels;
    double wide_bend_scale[16];

    void ResetChip();
    bool IsDrumChannel(uint8_t channel) const;
    void AllSoundOff(uint8_t channel);
    void UpdateBendScale(uint8_t channel);
    uint16_t PitchRegisters(uint16_t detune, uint8_t block, uint8_t channel, double modulation = 1.0);
    double ModulationScale(const voiceStruct &voice) const;
    void UpdateVoicePitch(int voice);
    void RefreshModulation(uint8_t channel);
    void UpdateModulation();
    uint16_t NATV_CalcBend(uint16_t detune, uint16_t bend, uint16_t range);
    uint8_t NATV_CalcVolume(uint8_t reg, uint8_t velocity, uint8_t channel);
    void NATV_CalcNewVolume(uint8_t channel);
    void note_on(uint8_t channel, uint8_t note, uint8_t velocity);
    void note_off(uint8_t channel, uint8_t note);
    void voice_on(int voice);
    void voice_off(int voice);
    void hold_controller(uint8_t channel, uint8_t value);
    void find_voice(bool first, bool second, uint8_t channel, uint8_t note);
    void setup_voice(int voice, int offset, int channel, int note, int velocity);
    void setup_operator(int offset, int note, int velocity, uint16_t reg,
                        int fixed_pitch, int rel_velocity, int channel, int op, int voice);
    int steal_voice(int allowed, int excluded = -1);
    void MidiAllNotesOff();
    uint32_t MidiCalcFAndB(uint32_t pitch, uint8_t block);
    void MidiPitchBend(uint8_t channel, uint16_t bend);
};
#endif
