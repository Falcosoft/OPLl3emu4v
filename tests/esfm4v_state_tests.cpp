#include "ESFMSynth.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

// Test-only friend access; no additional C API/DLL exports are needed.
struct ESFMTestAccess {
    static void key_edges() {
        // Every native key register (including both halves of voices 16/17)
        // and every OPL3-compatible channel must preserve both edge orders.
        for (int native = 0; native < 2; ++native) {
            for (int key = 0; key < (native ? 20 : 18); ++key) {
                esfm_chip chip;
                ESFM_init(&chip);
                ESFM_write_port(&chip, 2, 5);
                ESFM_write_port(&chip, 3, native ? 0x80 : 1);
                const unsigned reg = native ? 0x240 + key : 0xb0 + key % 9 + (key / 9) * 0x100;
                const unsigned on = native ? 1 : 0x20;
                // An immediate on/off must reach the chip in separate cycles.
                ESFM_write_reg_buffered_fast(&chip, reg, on);
                ESFM_write_reg_buffered_fast(&chip, reg, 0);
                int16_t out[2];
                ESFM_generate(&chip, out);
                CHECK(native ? (ESFM_readback_reg(&chip, reg) & 1) != 0 : chip.channels[key].key_on);
                ESFM_generate(&chip, out);
                CHECK(native ? (ESFM_readback_reg(&chip, reg) & 1) == 0 : !chip.channels[key].key_on);
                // Retain the existing off/on retrigger protection as well.
                ESFM_write_reg_buffered_fast(&chip, reg, 0);
                ESFM_write_reg_buffered_fast(&chip, reg, on);
                ESFM_generate(&chip, out);
                CHECK(native ? (ESFM_readback_reg(&chip, reg) & 1) == 0 : !chip.channels[key].key_on);
                ESFM_generate(&chip, out);
                CHECK(native ? (ESFM_readback_reg(&chip, reg) & 1) != 0 : chip.channels[key].key_on);
            }
        }
    }
    static void rollover() {
        ESFMSynth s;
        for (int i = 0; i < 16; ++i) {
            s.voice_table[i].flags1 = 1;
            s.voice_table[i].bChannel = 0;
            s.voice_table[i].wTime = 2;
        }
        s.gwTimer = 3;
        s.voice_table[0].wTime = 1;     // Age 2, most recent candidate.
        s.voice_table[1].wTime = 65530; // Age 9, oldest across the wrap.
        CHECK(s.steal_voice(0) == 1);
        CHECK(s.voice_table[0].flags1 == 1);
        CHECK(s.voice_table[1].flags1 == 2);
        // Exclusion for a mandatory second layer must still hold after wrap.
        CHECK(s.steal_voice(0, 1) == 0);
        // Allocation of free voices already used narrowed ages; keep that path.
        s.fmreset();
        for (int i = 0; i < 18; ++i) s.voice_table[i].wTime = 2;
        s.gwTimer = 3; s.voice_table[5].wTime = 65530;
        s.find_voice(true, true, 0, 60);
        CHECK(s.voice1 == 5 && s.voice2 != 5);
    }
    static void wide_bends() {
        ESFMSynth s;
        // Every MIDI sensitivity and wheel value: no table overreads or
        // frequency wrap on the extended path. Physical ESFM bounds apply.
        s.MidiMessage(0xb0u | (101u << 8));
        s.MidiMessage(0xb0u | (100u << 8));
        for (int range = 0; range < 128; ++range) {
            s.MidiMessage(0xb0u | (6u << 8) | (static_cast<unsigned>(range) << 16));
            CHECK(s.gbChanBendRange[0] == range);
            unsigned last = 0;
            for (int bend = 0; bend < 16384; ++bend) {
                s.giBend[0] = static_cast<short>(bend);
                s.UpdateBendScale(0);
                const unsigned reg = s.PitchRegisters(577, 4, 0);
                CHECK(reg <= 0x1fff);
                const unsigned freq = (reg & 1023) << ((reg >> 10) & 7);
                if (range > 24) { CHECK(freq >= last); CHECK(freq > 0); }
                last = freq;
            }
        }
        s.gbChanBendRange[0] = 48;
        s.giBend[0] = 0; s.UpdateBendScale(0);
        unsigned reg = s.PitchRegisters(577, 4, 0);
        CHECK(((reg & 1023) << (reg >> 10)) == 577); // Four octaves down.
        s.giBend[0] = 16383; s.UpdateBendScale(0);
        reg = s.PitchRegisters(577, 0, 0);
        CHECK(((reg & 1023) << (reg >> 10)) == 577 * 16); // Four octaves up.
        s.gbChanBendRange[0] = 127;
        s.UpdateBendScale(0);
        CHECK(s.PitchRegisters(970, 7, 0) == 0x1fff); // Physical ceiling.
        s.giBend[0] = 0; s.UpdateBendScale(0);
        CHECK(s.PitchRegisters(514, 0, 0) == 1); // Physical floor.
        s.giBend[0] = 0x2000; s.UpdateBendScale(0);
        CHECK(s.PitchRegisters(577, 4, 0) == (4 * 1024 + 577));
    }
};

int main() {
    ESFMTestAccess::key_edges();
    ESFMTestAccess::rollover();
    ESFMTestAccess::wide_bends();
    std::puts("ESFM: key edges, NT4-style rollover and all 128 bend sensitivities passed.");
}
