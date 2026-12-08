#include <windows.h>
#include "OPLSynth.h"
#include "c_interface.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <algorithm>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAILED line %d: %s\n",__LINE__,#x); std::exit(1); } } while (0)
static void midi(opl3emu_context c, unsigned status, unsigned a, unsigned b=0) {
    opl3emu_writemididata(c, status | (a << 8) | (b << 16));
}
static std::vector<short> render(opl3emu_context c, int frames) {
    std::vector<short> s(frames*2);
    opl3emu_getsample(c, &s[0], frames);
    return s;
}
static bool audible(const std::vector<short>& s, int minimumRange=20) {
    return int(*std::max_element(s.begin(),s.end()))-int(*std::min_element(s.begin(),s.end()))>minimumRange;
}
static void sine(opl3emu_context c) {
    Bit8u sbi[11]={0x21,0x21,63,0,0xf0,0xf0,5,5,0,0,0};
    // Fat Man program 0 is a single 2-op patch. Keep its existing note mapping.
    opl3emu_setpatch_sbi(c,0,0,sbi,sizeof(sbi));
    opl3emu_setbank(c,0);
}
static double pitch(const std::vector<short>& s,int rate) {
    double first=0,last=0;int crossings=0;
    for (unsigned i=unsigned(rate/10);i+1<s.size()/2;++i) {
        double a=s[i*2],b=s[i*2+2];
        if(a<0&&b>=0) {last=i-a/(b-a);if(!crossings++)first=last;}
    }
    CHECK(crossings>10);
    return rate*(crossings-1)/(last-first);
}
int main() {
    CHECK(opl3emu_getemulator(NULL)==-1);
    CHECK(opl3emu_setemulator(NULL,2)==0);
    const int rates[]={44100,49716,96000};
    for(int e=0;e<3;++e) for(int r=0;r<3;++r) {
        opl3emu_context a=opl3emu_create_context(NULL),b=opl3emu_create_context(NULL);
        opl3emu_init(a,rates[r]);opl3emu_init(b,rates[r]);
        CHECK(opl3emu_getemulator(a)==0);
        CHECK(opl3emu_setemulator(a,e)&&opl3emu_setemulator(b,e));
        CHECK(!opl3emu_setemulator(a,-1)&&!opl3emu_setemulator(a,3));
        CHECK(opl3emu_getemulator(a)==e);
        sine(a);sine(b);
        midi(a,0x90,69,127);midi(b,0x90,69,127);
        const std::vector<short> full=render(a,rates[r]);
        std::vector<short> pieces;
        int remaining=rates[r],step=1;
        while(remaining) {
            int n=(std::min)(remaining,step);
            std::vector<short> s=render(b,n);pieces.insert(pieces.end(),s.begin(),s.end());
            remaining-=n;step=(step*7)%257+1;
        }
        CHECK(audible(full));CHECK(full==pieces);
        double hz=pitch(full,rates[r]);
        std::printf("backend %d, rate %d: %.3f Hz\n",e,rates[r],hz);
        CHECK(hz>435&&hz<445);
        // Exercise channel 16 and independent MIDI/context state.
        opl3emu_boardreset(a);opl3emu_boardreset(b);
        CHECK(opl3emu_getemulator(a)==e);
        midi(a,0x9f,69,127);midi(b,0x90,69,127);
        CHECK(audible(render(a,4096)));CHECK(audible(render(b,4096)));
        // CC1 remains the original MIDI engine's block-updated modulation.
        midi(a,0xbf,1,127);CHECK(audible(render(a,4096)));
        opl3emu_free_context(a);opl3emu_free_context(b);
    }
    // Exercise every stock melodic patch and GM drum in OPL-compatible mode.
    // These are the original OPL3 banks, without installing native ESS banks.
    for (int bank=0;bank<3;++bank) {
        opl3emu_context stock=opl3emu_create_context(NULL);
        opl3emu_init(stock,49716);CHECK(opl3emu_setemulator(stock,2));
        opl3emu_setbank(stock,bank);
        for (int program=0;program<128;++program) {
            opl3emu_boardreset(stock);midi(stock,0xc0,program);
            midi(stock,0x90,60,127);
            const std::vector<short> patch=render(stock,8192);
            // Some original sound-effect patches are extremely quiet (e.g.
            // Fat Man 126 on all three cores), but must still produce a signal.
            CHECK(audible(patch,0));
        }
        for (int note=35;note<=81;++note) {
            opl3emu_boardreset(stock);midi(stock,0x99,note,127);
            CHECK(audible(render(stock,8192),0)); // Triangle drums are also very quiet.
        }
        opl3emu_boardreset(stock);
        for (int voice=0;voice<18;++voice) midi(stock,0x90,48+voice,100);
        CHECK(opl3emu_getactivevoicecount(stock)==18);
        CHECK(audible(render(stock,8192)));
        opl3emu_free_context(stock);
    }
    opl3emu_context c=opl3emu_create_context(NULL);opl3emu_init(c,49716);sine(c);
    midi(c,0xc0,40);
    for(int round=0;round<3;++round) for(int e=0;e<3;++e) {
        CHECK(opl3emu_setemulator(c,e));CHECK(opl3emu_getpatch(c,0)==40);
        CHECK(opl3emu_getactivevoicecount(c)==0);
        CHECK(!audible(render(c,256))); // No frozen tails revive after switching.
        midi(c,0xc0,0);midi(c,0x90,69,127);CHECK(audible(render(c,2048)));
        midi(c,0xc0,40);
    }
    opl3emu_usenukedopl3(c,true);CHECK(opl3emu_getemulator(c)==1);
    opl3emu_usenukedopl3(c,false);CHECK(opl3emu_getemulator(c)==0);
    opl3emu_free_context(c);
    std::puts("OPL3: three backends, legacy API, sample rates, fragmentation, modulation and switching passed.");
}
