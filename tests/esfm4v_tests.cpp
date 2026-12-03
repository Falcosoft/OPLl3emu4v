#include "esfm4v.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <cmath>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
static void midi(esfm_context c, int status, int a, int b = 0) {
    esfm_write_midi(c, uint32_t(status) | (uint32_t(a) << 8) | (uint32_t(b) << 16));
}
static std::vector<int16_t> render(esfm_context c, int frames) {
    std::vector<int16_t> samples(frames * 2);
    esfm_render(c, samples.data(), frames);
    return samples;
}
static bool audible(const std::vector<int16_t> &s) {
    return int(*std::max_element(s.begin(), s.end())) - int(*std::min_element(s.begin(), s.end())) > 20;
}

static std::vector<uint8_t> banks[2];
static bool select_bank(esfm_context c, int bank) {
    return esfm_set_bank(c, bank) != 0;
}

// One sustained sine carrier isolates pitch from real banks' FM harmonics.
static std::vector<uint8_t> sine_bank(bool fixed = false) {
    std::vector<uint8_t> bank(548, 0);
    bank[1] = 2; // Program 0 at offset 512.
    bank[512] = fixed ? 0xf0 : 0;
    for (int op = 0; op < 4; ++op) {
        const int offset = 516 + op * 8;
        bank[offset] = 0x21; // Sustain, multiplier 1, no hardware vibrato.
        bank[offset + 1] = 63;
        bank[offset + 2] = 0xf0;
        bank[offset + 3] = 1; // Slow release, for tail-pitch checks.
        bank[offset + 4] = fixed ? 0x41 : 0;
        bank[offset + 5] = fixed ? 0x12 : 0;
        bank[offset + 6] = 0x30;
    }
    bank[517] = 0;
    bank[523] = 0xe0; // Only operator 0 contributes to output.
    return bank;
}
static double pitch(const std::vector<int16_t> &sound, int begin, int frames) {
    double first = 0, last = 0;
    int crossings = 0;
    for (int i = begin; i < begin + frames - 1; ++i) {
        const int lo = sound[i * 2], hi = sound[i * 2 + 2];
        if (lo < 0 && hi >= 0) {
            last = i - double(lo) / (hi - lo);
            if (!crossings++) first = last;
        }
    }
    CHECK(crossings > 2);
    return 49716.0 * (crossings - 1) / (last - first);
}
static void fine_tuning_tests() {
    // Original NATV.C uses a signed char for fine detune. Compare its expected
    // FNUM/block with a fixed-frequency carrier, independently of our decoder.
    const struct { int note; uint8_t fine; uint16_t fnum; uint8_t block; } cases[] = {
        {60, 0x00, 686, 3}, {60, 0x40, 689, 3}, {60, 0xf0, 685, 3},
        {60, 0xc0, 683, 3}, {60, 0x80, 680, 3},
        {69, 0x00, 577, 4}, {69, 0x40, 578, 4}, {69, 0x7c, 580, 4},
        {69, 0xf0, 576, 4}, {69, 0xc0, 575, 4}, {69, 0x80, 573, 4},
        {69, 0xfc, 576, 4}
    };
    esfm_context a = esfm_create_context(), b = esfm_create_context();
    CHECK(a && b);
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        auto tuned = sine_bank(), fixed = sine_bank();
        tuned[520] = cases[i].fine;
        fixed[512] = 0x10; // Fixed frequency for the audible carrier only.
        fixed[520] = uint8_t(cases[i].fnum);
        fixed[521] = uint8_t((cases[i].fnum >> 8) | (cases[i].block << 2));
        CHECK(esfm_load_bank(a, tuned.data(), uint32_t(tuned.size())));
        CHECK(esfm_load_bank(b, fixed.data(), uint32_t(fixed.size())));
        esfm_reset(a); esfm_reset(b);
        midi(a, 0x90, cases[i].note, 127); midi(b, 0x90, cases[i].note, 127);
        const auto actual = render(a, 8192), expected = render(b, 8192);
        if (actual != expected) std::fprintf(stderr, "Fine tuning case %u: note %d, byte %02x\n", i, cases[i].note, cases[i].fine);
        CHECK(actual == expected);
        // A center pitch-bend refresh must preserve the corrected cached pitch.
        midi(a, 0xe0, 0, 64); midi(b, 0xe0, 0, 64);
        CHECK(render(a, 8192) == render(b, 8192));
    }
    esfm_free_context(a); esfm_free_context(b);
}
static void modulation_tests() {
    esfm_context a = esfm_create_context(), b = esfm_create_context();
    CHECK(a && b);
    // CC1 is inaudible by default, including channel 16 and both ESS banks.
    for (int bank = 0; bank < 2; ++bank) for (int channel : {0, 15}) {
        select_bank(a, bank); select_bank(b, bank);
        esfm_reset(a); esfm_reset(b);
        midi(a, 0xb0 + channel, 1, 127);
        midi(a, 0x90 + channel, 69, 100); midi(b, 0x90 + channel, 69, 100);
        CHECK(render(a, 8000) == render(b, 8000));
        // Enabling mid-note must pick up the remembered CC1 immediately.
        esfm_enable_modulation(a, 1);
        CHECK(render(a, 8000) != render(b, 8000));
        esfm_enable_modulation(a, 0);
    }
    auto bank = sine_bank();
    CHECK(esfm_load_bank(a, bank.data(), uint32_t(bank.size())));
    CHECK(esfm_load_bank(b, bank.data(), uint32_t(bank.size())));
    esfm_reset(a); esfm_reset(b);
    esfm_enable_modulation(a, 1);
    midi(a, 0x90, 69, 127); midi(b, 0x90, 69, 127);
    // Enabled with CC1=0 must also retain the exact original audio.
    const auto base = render(a, 8000);
    CHECK(base == render(b, 8000));
    const double center = pitch(base, 0, 8000);
    CHECK(center > 430 && center < 445);
    midi(a, 0xb0, 1, 127);
    const auto modulated = render(a, 16000);
    double lowest = 1e6, highest = 0;
    for (int i = 0; i < 16000; i += 1000) {
        const double hz = pitch(modulated, i, 1000);
        lowest = std::min(lowest, hz); highest = std::max(highest, hz);
    }
    // About +/-50 cents at CC1=127; fixed 388 Hz control sampling is allowed.
    CHECK(lowest < center * .98 && lowest > center * .965);
    CHECK(highest > center * 1.02 && highest < center * 1.035);
    CHECK(esfm_get_active_voices(a) == 1);
    // CC1 on another channel must not change this voice.
    midi(a, 0xb0, 1, 0);
    midi(a, 0xbf, 1, 127);
    CHECK(std::abs(pitch(render(a, 8000), 0, 8000) - center) < .15);
    // Disabling or resetting controllers restores the original pitch mid-note.
    midi(a, 0xb0, 1, 127); render(a, 2000);
    esfm_enable_modulation(a, 0);
    CHECK(std::abs(pitch(render(a, 8000), 0, 8000) - center) < .15);
    esfm_enable_modulation(a, 1); render(a, 2000);
    midi(a, 0xe0, 127, 127);
    CHECK(pitch(render(a, 8000), 0, 8000) > center * 1.08);
    midi(a, 0xb0, 121, 0);
    CHECK(std::abs(pitch(render(a, 8000), 0, 8000) - center) < .15);
    midi(a, 0xb0, 1, 127); render(a, 2000);
    midi(a, 0x80, 69); midi(a, 0xb0, 1, 0);
    CHECK(esfm_get_active_voices(a) == 0);
    CHECK(std::abs(pitch(render(a, 8000), 0, 8000) - center) < .15);
    // Fixed-frequency operators, including custom percussion, stay untouched.
    bank = sine_bank(true);
    CHECK(esfm_load_bank(a, bank.data(), uint32_t(bank.size())));
    CHECK(esfm_load_bank(b, bank.data(), uint32_t(bank.size())));
    esfm_reset(a); esfm_reset(b);
    midi(a, 0xb0, 1, 127);
    midi(a, 0x90, 69, 127); midi(b, 0x90, 69, 127);
    CHECK(render(a, 16000) == render(b, 16000));
    // Reset clears CC1 while retaining the option; bank/rate changes retain it.
    for (int rate : {8000, 44100, 48000, 49716, 96000, 384000}) {
        select_bank(a, 0); select_bank(b, 0);
        esfm_reset(a); esfm_reset(b);
        esfm_init(a, rate); esfm_init(b, rate);
        esfm_enable_modulation(b, 1);
        midi(a, 0xb0, 1, 127); midi(b, 0xb0, 1, 127);
        select_bank(a, 1); select_bank(b, 1);
        midi(a, 0x90, 69, 100); midi(b, 0x90, 69, 100);
        const auto whole = render(a, 4096);
        std::vector<int16_t> pieces;
        for (int i = 0; i < 4096;) {
            const int count = std::min(4096 - i, i % 137 + 1);
            const auto part = render(b, count);
            pieces.insert(pieces.end(), part.begin(), part.end()); i += count;
        }
        CHECK(whole == pieces);
        esfm_enable_modulation(b, 0);
        CHECK(render(a, 8000) != render(b, 8000));
    }
    // Exercise dense wheel/bend traffic, stealing, drums and both layers.
    for (int stock = 0; stock < 2; ++stock) {
        select_bank(a, stock); esfm_reset(a);
        for (int ch = 0; ch < 16; ++ch) {
            midi(a, 0xc0 + ch, 48); midi(a, 0x90 + ch, 60, 127);
        }
        for (int value = 0; value < 128; ++value) {
            for (int ch = 0; ch < 16; ++ch) {
                midi(a, 0xb0 + ch, 1, value); midi(a, 0xe0 + ch, value, value);
            }
            render(a, 128);
        }
        CHECK(esfm_get_active_voices(a) <= 18);
    }
    esfm_free_context(a); esfm_free_context(b);
}

static void sound_off_tests() {
    esfm_context a = esfm_create_context(), b = esfm_create_context();
    auto bank = sine_bank();
    CHECK(esfm_load_bank(a, bank.data(), uint32_t(bank.size())));
    CHECK(esfm_load_bank(b, bank.data(), uint32_t(bank.size())));
    // Cover key-held, pedal-held and already-releasing voices with long tails.
    for (int kind = 0; kind < 3; ++kind) {
        esfm_reset(a);
        if (kind == 1) midi(a, 0xb0, 64, 127);
        midi(a, 0x90, 69, 127); CHECK(audible(render(a, 2048)));
        if (kind) midi(a, 0x80, 69);
        midi(a, 0xb0, 120, 0);
        CHECK(esfm_get_active_voices(a) == 0);
        render(a, 16); // Drain the native write/output and resampling pipeline.
        const auto silence = render(a, 2048);
        CHECK(std::count(silence.begin(), silence.end(), 0) == int(silence.size()));
        midi(a, 0xb0, 7, 127); midi(a, 0xb0, 11, 127); midi(a, 0xe0, 127, 127);
        CHECK(!audible(render(a, 1024))); // Later controllers cannot revive tails.
        midi(a, 0x90, 72, 127); CHECK(audible(render(a, 2048)));
    }
    // Kill just one channel; the other channel must keep its exact waveform.
    esfm_reset(a); esfm_reset(b);
    midi(a, 0x90, 60, 127);
    midi(a, 0x91, 72, 127); midi(b, 0x91, 72, 127);
    render(a, 2048); render(b, 2048);
    midi(a, 0xb0, 120, 0);
    render(a, 16); render(b, 16);
    CHECK(esfm_get_active_voices(a) == 1);
    CHECK(render(a, 2048) == render(b, 2048));
    // Retain the requested original CC123+sustain behavior.
    esfm_reset(a); midi(a, 0xb0, 64, 127); midi(a, 0x90, 69, 127);
    render(a, 512); midi(a, 0xb0, 123, 0);
    CHECK(esfm_get_active_voices(a) == 0 && audible(render(a, 1024)));
    esfm_free_context(a); esfm_free_context(b);
}

static void gs_drum(esfm_context c, int channel, int value, bool valid = true) {
    const uint8_t part = uint8_t(channel == 9 ? 0 : (channel < 9 ? channel + 1 : channel));
    uint8_t data[] = {0xf0,0x41,0x10,0x42,0x12,0x40,uint8_t(0x10 + part),0x15,uint8_t(value),0,0xf7};
    data[9] = uint8_t((-int(data[5] + data[6] + data[7] + data[8])) & 127);
    if (!valid) data[9] ^= 1;
    esfm_play_sysex(c, data, sizeof(data));
}

static void drum_channel_tests() {
    const uint8_t gm[] = {0xf0,0x7e,0x7f,9,1,0xf7};
    const uint8_t gm2[] = {0xf0,0x7e,0x7f,9,3,0xf7};
    const uint8_t gs[] = {0xf0,0x41,0x10,0x42,0x12,0x40,0,0x7f,0,0x41,0xf7};
    const uint8_t sc88[] = {0xf0,0x41,0x10,0x42,0x12,0,0,0x7f,0,1,0xf7};
    const uint8_t xg[] = {0xf0,0x43,0x10,0x4c,0,0,0x7e,0,0xf7};
    esfm_context a = esfm_create_context(), b = esfm_create_context();
    for (int bank = 0; bank < 2; ++bank) {
        select_bank(a, bank); select_bank(b, bank);
        esfm_play_sysex(a, gs, sizeof(gs));
        for (int ch = 0; ch < 16; ++ch) {
            if (ch != 9) midi(a, 0xc0 + ch, 40);
            gs_drum(a, ch, 1);
            CHECK(esfm_get_patch(a, ch) == 128);
        }
        // GS part-to-channel mapping and independent removal of every part.
        for (int ch = 0; ch < 16; ++ch) {
            gs_drum(a, ch, 0);
            CHECK(esfm_get_patch(a, ch) == (ch == 9 ? 0 : 40));
        }
        gs_drum(a, 0, 1, false); CHECK(esfm_get_patch(a, 0) == 40);
        gs_drum(a, 0, 2); midi(a, 0xc0, 100);
        CHECK(esfm_get_patch(a, 0) == 128);
        gs_drum(a, 0, 0); CHECK(esfm_get_patch(a, 0) == 40);
        // Added drum channels render the same ESS instruments as default ch10.
        gs_drum(a, 0, 1);
        esfm_reset(b);
        midi(a, 0x90, 38, 100); midi(b, 0x99, 38, 100);
        CHECK(render(a, 4096) == render(b, 4096));
        esfm_play_sysex(a, xg, sizeof(xg));
        for (int ch = 0; ch < 16; ++ch) CHECK(esfm_get_patch(a, ch) == (ch == 9 ? 128 : 0));
        midi(a, 0xb0, 0, 127); midi(a, 0xbf, 0, 127); midi(a, 0xb9, 0, 0);
        CHECK(esfm_get_patch(a, 0) == 128 && esfm_get_patch(a, 15) == 128 && esfm_get_patch(a, 9) == 128);
        midi(a, 0xb0, 0, 0); CHECK(esfm_get_patch(a, 0) == 0);
        CHECK(select_bank(a, 1 - bank)); esfm_init(a, 96000);
        CHECK(esfm_get_patch(a, 15) == 128); // Bank/rate changes retain roles/mode.
        midi(a, 0xbf, 0, 0); CHECK(esfm_get_patch(a, 15) == 0);
        esfm_init(a, 49716);
        esfm_play_sysex(a, gm2, sizeof(gm2));
        midi(a, 0xb0, 0, 120); midi(a, 0xbf, 0, 120);
        CHECK(esfm_get_patch(a, 0) == 128 && esfm_get_patch(a, 15) == 128);
        midi(a, 0xb9, 0, 121); CHECK(esfm_get_patch(a, 9) == 0);
        midi(a, 0xb0, 0, 121); CHECK(esfm_get_patch(a, 0) == 0);
        esfm_play_sysex(a, sc88, sizeof(sc88));
        midi(a, 0xbf, 0, 127); CHECK(esfm_get_patch(a, 15) == 0); // GS ignores XG bank semantics.
        gs_drum(a, 15, 1); CHECK(esfm_get_patch(a, 15) == 128);
        esfm_play_sysex(a, gm, sizeof(gm));
        midi(a, 0xb0, 0, 127); CHECK(esfm_get_patch(a, 0) == 0);
        CHECK(esfm_get_patch(a, 9) == 128 && esfm_get_patch(a, 15) == 0);
        CHECK(esfm_get_patch(b, 0) == 0); // Context isolation.
    }
    esfm_free_context(a); esfm_free_context(b);
}
// BOSTON.MID sends Note On and velocity-zero Note On at the same tick for
// almost every drum. A fast buffered key-on must reach an envelope cycle
// before the following key-off, just as when one native sample separates them.
static void zero_length_note_tests() {
    const int notes[] = {35, 40, 42, 44, 45, 46, 49, 57, 59, 69, 81};
    esfm_context a = esfm_create_context(), b = esfm_create_context();
    CHECK(a && b);
    for (int bank = 0; bank < 2; ++bank) {
        for (int off = 0; off < 2; ++off) {
            for (unsigned n = 0; n < sizeof(notes) / sizeof(notes[0]); ++n) {
                CHECK(select_bank(a, bank) && select_bank(b, bank));
                midi(a, 0x99, notes[n], 127);
                midi(a, off ? 0x89 : 0x99, notes[n], 0);
                midi(b, 0x99, notes[n], 127);
                auto expected = render(b, 1);
                midi(b, off ? 0x89 : 0x99, notes[n], 0);
                const auto tail = render(b, 8191);
                expected.insert(expected.end(), tail.begin(), tail.end());
                const auto actual = render(a, 8192);
                CHECK(audible(actual));
                CHECK(actual == expected);
                CHECK(esfm_get_active_voices(a) == 0);
            }
        }
        // Sample-rate conversion and render fragmentation must not lose hits.
        const int rates[] = {44100, 96000};
        for (unsigned r = 0; r < sizeof(rates) / sizeof(rates[0]); ++r) {
            const int rate = rates[r];
            esfm_init(a, rate); esfm_init(b, rate);
            CHECK(select_bank(a, bank) && select_bank(b, bank));
            midi(a, 0x99, 35, 127); midi(a, 0x99, 35, 0);
            midi(b, 0x99, 35, 127); midi(b, 0x99, 35, 0);
            const auto actual = render(a, 2048);
            std::vector<int16_t> fragmented;
            for (int i = 0; i < 2048; ++i) {
                const auto frame = render(b, 1);
                fragmented.insert(fragmented.end(), frame.begin(), frame.end());
            }
            CHECK(audible(actual) && actual == fragmented);
        }
        esfm_init(a, 49716); esfm_init(b, 49716);
    }
    esfm_free_context(a); esfm_free_context(b);
}

int main(int argc, char **argv) {
    CHECK(argc == 2);
    const char *names[] = {"bnk_common.bin", "bnk_NT4.bin"};
    for (int i = 0; i < 2; ++i) {
        std::ifstream f(std::string(argv[1]) + "/" + names[i], std::ios::binary);
        CHECK(f.good());
        banks[i].assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        CHECK(banks[i].size() >= 512);
    }
    CHECK(esfm_get_version() == 0x10005);
    fine_tuning_tests();
    modulation_tests();
    sound_off_tests();
    drum_channel_tests();
    zero_length_note_tests();
    esfm_context a = esfm_create_context(), b = esfm_create_context();
    CHECK(a && b);
    // A fresh context plays the embedded Common bank without any file load.
    midi(a, 0x90, 60, 100);
    CHECK(audible(render(a, 4096)));
    esfm_reset(a);
    // Embedded and explicit loading must produce identical output in both banks.
    for (int bank = 0; bank < 2; ++bank) {
        CHECK(select_bank(a, bank));
        CHECK(esfm_load_bank(b, banks[bank].data(), uint32_t(banks[bank].size())));
        esfm_reset(a); esfm_reset(b);
        midi(a, 0x90, 60, 100); midi(b, 0x90, 60, 100);
        CHECK(render(a, 4096) == render(b, 4096));
    }
    CHECK(select_bank(a,0) && select_bank(b,0));
    CHECK(!audible(render(b, 256)));
    midi(a, 0x90, 60, 100);
    CHECK(audible(render(a, 4096)));
    CHECK(esfm_get_active_voices(a) > 0);
    CHECK(esfm_get_active_voices(b) == 0);
    midi(a, 0xc0, 40);
    CHECK(esfm_get_patch(a, 0) == 40 && esfm_get_patch(b, 0) == 0);
    CHECK(esfm_get_patch(a, 9) == 128);
    esfm_init(a, 96000);
    CHECK(esfm_get_patch(a, 0) == 40 && esfm_get_active_voices(a) > 0);
    CHECK(select_bank(a, 1));
    CHECK(esfm_get_patch(a, 0) == 40 && esfm_get_active_voices(a) == 0);

    // Bank switching and every melodic program / drum note on both ESS banks.
    esfm_init(a, 49716);
    for (int bank = 0; bank < 2; ++bank) {
        CHECK(select_bank(a, bank));
        for (int p = 0; p < 128; ++p) {
            esfm_reset(a);
            midi(a, 0xc0, p); midi(a, 0x90, 60, 100);
            const auto sound = render(a, 16384);
            if (!audible(sound)) std::fprintf(stderr, "Silent bank %d program %d\n", bank, p);
            CHECK(audible(sound));
            midi(a, 0x80, 60);
            CHECK(esfm_get_active_voices(a) == 0);
            midi(a, 0x99, p, 100); render(a, 512); midi(a, 0x89, p);
        }
    }
    CHECK(!select_bank(a, 2));
    CHECK(!select_bank(a, -1));

    // Sustain and voice stealing; simultaneous notes must never exceed the chip.
    esfm_reset(a); midi(a, 0xb0, 64, 127); midi(a, 0x90, 60, 100); midi(a, 0x80, 60);
    CHECK(esfm_get_active_voices(a) > 0);
    midi(a, 0xb0, 64, 0); CHECK(esfm_get_active_voices(a) == 0);
    for (int ch = 0; ch < 16; ++ch) for (int note = 30; note < 80; ++note) midi(a, 0x90 + ch, note, 100);
    CHECK(esfm_get_active_voices(a) > 0 && esfm_get_active_voices(a) <= 18);

    // Exercise all controller values and bend limits under ASan/UBSan too.
    for (int v = 0; v < 128; ++v) {
        midi(a, 0xb0, 7, v); midi(a, 0xb0, 11, v);
        midi(a, 0xb0, 101, 0); midi(a, 0xb0, 100, 0); midi(a, 0xb0, 6, v);
        midi(a, 0xe0, 0, 0); midi(a, 0xe0, 127, 127); render(a, 8);
    }

    // Render calls may be fragmented arbitrarily without phase discontinuities.
    for (int rate : {22050, 44100, 48000, 49716, 96000, 192000}) {
        select_bank(a, 0); select_bank(b, 0);
        esfm_reset(a); esfm_reset(b);
        esfm_init(a, rate); esfm_init(b, rate);
        midi(a, 0x90, 69, 100); midi(b, 0x90, 69, 100);
        const auto whole = render(a, 4096);
        std::vector<int16_t> pieces;
        for (int i = 0; i < 4096; ++i) { const auto frame = render(b, 1); pieces.insert(pieces.end(), frame.begin(), frame.end()); }
        CHECK(whole == pieces);
        CHECK(audible(whole));
    }

    const uint8_t gm[] = {0xf0,0x7e,0x7f,9,1,0xf7};
    esfm_play_sysex(a, gm, sizeof(gm));
    CHECK(esfm_get_patch(a,0) == 0 && esfm_get_active_voices(a) == 0);
    auto silence = render(a, 1024); CHECK(std::count(silence.begin(),silence.end(),0) == int(silence.size()));
    const uint8_t mute[] = {0xf0,0x7f,0x7f,4,1,0,0,0xf7};
    esfm_play_sysex(a,mute,sizeof(mute)); midi(a,0x90,60,100);
    silence = render(a,1024); CHECK(std::count(silence.begin(),silence.end(),0) == int(silence.size()));
    esfm_play_sysex(a,gm,sizeof(gm)); midi(a,0x90,60,100); CHECK(audible(render(a,4096)));

    // The existing memory-bank API also accepts a compatible modified bank.
    auto custom = banks[0];
    const unsigned piano = custom[0] | (unsigned(custom[1]) << 8);
    custom[piano + 5] ^= 1; // Change operator attenuation without altering format.
    CHECK(esfm_load_bank(a, custom.data(), uint32_t(custom.size())));
    midi(a, 0x90, 60, 100);
    CHECK(audible(render(a, 4096)));

    // Reject malformed bank offsets/layers without touching the old bank/state.
    uint8_t invalid[548] = {}; invalid[0] = 0xff; invalid[1] = 0xff;
    CHECK(!esfm_load_bank(a,invalid,sizeof(invalid)));
    invalid[0] = 0; invalid[1] = 2; invalid[512] = 2;
    CHECK(!esfm_load_bank(a,invalid,sizeof(invalid)));
    CHECK(!esfm_load_bank(a,nullptr,0));
    for (unsigned n = 0; n < sizeof(gm); ++n) esfm_play_sysex(a,gm,n);
    CHECK(esfm_get_active_voices(a) > 0);
    esfm_set_gain(a,0); silence=render(a,512); CHECK(std::count(silence.begin(),silence.end(),0) == int(silence.size()));
    esfm_free_context(a); esfm_free_context(b);
    std::puts("ESFM: banks, MIDI, isolation, resets, validation and resampling passed.");
}
