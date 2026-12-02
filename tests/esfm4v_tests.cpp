#include "esfm4v.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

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
int main(int argc, char **argv) {
    CHECK(argc == 2);
    const char *names[] = {"bnk_common.bin", "bnk_NT4.bin"};
    for (int i = 0; i < 2; ++i) {
        std::ifstream f(std::string(argv[1]) + "/" + names[i], std::ios::binary);
        CHECK(f.good());
        banks[i].assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        CHECK(banks[i].size() >= 512);
    }
    CHECK(esfm_get_version() == 0x10001);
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
