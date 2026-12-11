// Inspect MIDI-to-register results without changing the production API/ABI.
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <vector>
#define private public
#include "OPLSynth.h"
#undef private
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAILED line %d: %s\n",__LINE__,#x); std::exit(1); } } while (0)
static void midi(OPLSynth &s,int status,int a,int b=0) { s.WriteMidiData(status|(a<<8)|(b<<16)); }
static int render(OPLSynth &s,int frames) {
    std::vector<short> audio(frames*2);s.GetSample(&audio[0],frames);
    int peak=0;for(unsigned i=0;i<audio.size();++i) {int v=std::abs(int(audio[i]));if(v>peak)peak=v;}
    return peak;
}
static int voiceReg(int v) { return v<9?v:v+0x100-9; }
static double frequency(OPLSynth &s,int reg) {
    int b=s.registerShadow[0xb0+reg],f=s.registerShadow[0xa0+reg]|((b&3)<<8);
    return 49716.0*f*std::pow(2.0,((b>>2)&7)-20);
}
static void checkPitch(OPLSynth &s,int reg,int midiNote) {
    double actual=frequency(s,reg),expected=440*std::pow(2.0,(midiNote-69)/12.0);
    CHECK(std::fabs(actual-expected)<expected*0.005);
}
static void test_percussion(int engine,int bank,int rate) {
    OPLSynth *p=new OPLSynth();OPLSynth &s=*p;
    s.Init(rate);s.SetEmulator(engine);s.SetBank(bank);
    // Original-driver rhythm references resolve to MIDI notes 43 and 36.
    checkPitch(s,7,43);checkPitch(s,8,36);
    const int whistle[]={71,72},whistlePitch[]={96,99};
    for(int i=0;i<2;++i) {
        s.BoardReset();midi(s,0x99,whistle[i],127);int found=0;
        for(int v=0;v<18;++v) if(s.m_Voice[v].bOn) {
            checkPitch(s,voiceReg(v),whistlePitch[i]);++found;
        }
        CHECK(found==1);
    }
    // A short gate must not switch these drums into a slower release.
    const int fixedNotes[]={38,56,61,63,64,67,68,80};
    const int fixedRates[]={8,8,8,7,7,8,8,7};
    for(int i=0;i<8;++i) {
        s.BoardReset();midi(s,0x99,fixedNotes[i],127);
        int offset=0x14; // Shared hardware snare operator.
        if(fixedNotes[i]!=38) {
            int voice=-1;
            for(int v=0;v<18;++v)if(s.m_Voice[v].bOn)voice=v;
            CHECK(voice>=0);offset=gw2OpOffset[voice][1];
        }
        CHECK((s.registerShadow[AD_AD+offset]&15)==fixedRates[i]);
        CHECK((s.registerShadow[AD_SR+offset]&15)==fixedRates[i]);
    }
    // Mapped hardware drums and a melodic tom, before and after onset.
    const int drum[]={36,38,45,49,42};
    for(int i=0;i<5;++i) for(int pending=0;pending<2;++pending) {
        s.BoardReset();midi(s,0x99,drum[i],127);
        if(!pending)render(s,256);
        CHECK(s.GetActiveVoiceCount()==1);
        midi(s,0xb9,64,127);midi(s,0xb9,123); // Drums ignore sustain.
        CHECK(s.GetActiveVoiceCount()==0);
        CHECK((s.registerShadow[0xbd]&31)==0);
        render(s,256);CHECK(s.GetActiveVoiceCount()==0);
        CHECK((s.registerShadow[0xbd]&31)==0); // No queued retrigger.
    }
    // All Notes Off must not release another drum channel or melodic channel.
    s.BoardReset();s.m_DRUMCHANNEL|=1; // Existing GS/XG multi-drum channel state.
    midi(s,0x99,36,127);midi(s,0x90,42,127);midi(s,0x91,60,127);
    render(s,256);midi(s,0xb9,123);
    const int melodicLayers=bank==4?1:2; // The default upload bank now uses 2-op patches.
    CHECK(s.GetActiveVoiceCount()==1+melodicLayers); // One hardware drum plus the melodic note.
    CHECK((s.registerShadow[0xbd]&31)==1);
    midi(s,0xb0,123);CHECK(s.GetActiveVoiceCount()==melodicLayers);
    midi(s,0xb1,123);CHECK(s.GetActiveVoiceCount()==0);
    // A hit begun while muted and an already sounding hit must both become
    // digitally silent after the backend's small buffered/resampling delay.
    for(int i=0;i<5;++i) for(int mutedFirst=0;mutedFirst<2;++mutedFirst) {
        s.SetVolume((WORD)0);s.BoardReset();
        if(mutedFirst)s.SetVolume((WORD)50);
        midi(s,0x99,drum[i],127);
        if(!mutedFirst) {CHECK(render(s,64)>0);s.SetVolume((WORD)50);}
        render(s,256);CHECK(render(s,4096)==0);
        s.SetVolume((WORD)0);CHECK(render(s,4096)>0);
        // Resetting the MIDI engine at master mute must preserve the mute.
        s.SetVolume((WORD)50);s.BoardReset();midi(s,0x99,drum[i],127);
        render(s,256);CHECK(render(s,4096)==0);
    }
    delete p;
}
static void test_reset_controllers(int engine,int bank) {
    OPLSynth *p=new OPLSynth();OPLSynth &s=*p;s.Init(49716);s.SetEmulator(engine);s.SetBank(bank);
    if(bank==5) {
        Bit8u sbi[11]={0x21,0x21,63,0,0xf0,0xf0,5,5,0,0,0};
        s.SetPatch_Sbi(5,0,sbi,11);
    }
    midi(s,0xc0,0);midi(s,0xb0,7,100);midi(s,0x90,60,127);
    BYTE levels[512];std::memcpy(levels,s.registerShadow,sizeof(levels));
    midi(s,0xb0,11,0);render(s,4096);
    midi(s,0xb0,1,127);midi(s,0xe0,127,127);render(s,4096);
    midi(s,0xb0,121);
    CHECK(s.m_iExpThres[0]==127&&s.m_bModWheel[0]==0&&s.m_iBend[0]==0);
    CHECK(s.m_curVol[0]==100); // Reset controllers must not reset CC7.
    for(int v=0;v<18;++v) if(s.m_Voice[v].bOn) {
        for(int op=0;op<2;++op) {
            int reg=0x40+gw2OpOffset[v][op];CHECK(s.registerShadow[reg]==levels[reg]);
        }
        if(bank<3||bank==5) {
            int reg=voiceReg(v);CHECK(s.registerShadow[0xa0+reg]==levels[0xa0+reg]);
            CHECK(s.registerShadow[0xb0+reg]==levels[0xb0+reg]);
            CHECK(s.m_Voice[v].dwLFOVal==0);
        }
    }
    CHECK(render(s,4096)>64); // Held note recovers without a new Note On.
    // CC121 also restores expression for each hardware rhythm operator.
    if(bank==3||bank==4) {
        s.BoardReset();midi(s,0xb9,7,100);midi(s,0x99,42,127);
        std::memcpy(levels,s.registerShadow,sizeof(levels));
        midi(s,0xb9,11,0);midi(s,0xb9,121);
        CHECK(s.registerShadow[0x51]==levels[0x51]);
    }
    delete p;
}
static OPLSynth *sapi_volume_probe(int engine,int program,int velocity) {
    OPLSynth *s=new OPLSynth();s->Init(49716);s->SetEmulator(engine);s->SetBank(3);
    midi(*s,0xc0,program);midi(*s,0xb0,7,127);midi(*s,0x90,60,velocity);
    return s;
}
static void test_operator_velocity_roles(int engine) {
    const int programs[]={16,17,18,19,33,34,35,36,37,42};
    for(unsigned i=0;i<sizeof(programs)/sizeof(programs[0]);++i) {
        const int program=programs[i];
        OPLSynth *full=sapi_volume_probe(engine,program,127);
        OPLSynth *soft=sapi_volume_probe(engine,program,32);
        OPLSynth *quiet=sapi_volume_probe(engine,program,127);
        midi(*quiet,0xb0,7,0); // CC7 must update already held notes.
        int first=-1;
        for(int v=0;v<18;++v)if(full->m_Voice[v].bOn) {
            if(first<0)first=v;
            const int carrier=0x40+gw2OpOffset[v][1];
            const int loudTL=full->registerShadow[carrier]&63;
            CHECK((quiet->registerShadow[carrier]&63)>loudTL);
            if(program<=19)CHECK(soft->registerShadow[carrier]==full->registerShadow[carrier]);
        }
        CHECK(first>=0);
        if(program>=33) {
            // These bass/cello patches intentionally fix modulation depth,
            // while their unflagged carriers retain note-velocity dynamics.
            const int modulator=0x40+gw2OpOffset[first][0];
            const int carrier=0x40+gw2OpOffset[first][1];
            CHECK((full->sapiVoice[first].packed[9]&6)==4);
            CHECK(soft->registerShadow[modulator]==full->registerShadow[modulator]);
            CHECK((soft->registerShadow[carrier]&63)>(full->registerShadow[carrier]&63));
        }
        // Restored CC7/CC11 modulation-depth law, including held-note updates.
        for(int expression=127;expression>=64;expression-=63) {
            midi(*quiet,0xb0,11,expression);
            for(int v=0;v<18;++v)if(quiet->m_Voice[v].bOn) {
                const OPLSynth::SapiVoice &sv=quiet->sapiVoice[v];
                if(sv.patch.bAtC0[0]&1)continue; // Additive outputs retain the legacy table.
                const int orig=sv.patch.op[0].bAt40&63;
                const int amplitude=63*expression/127; // Velocity 127, CC7 zero.
                const int expected=63-((63-orig)*amplitude+1)/127;
                CHECK((quiet->registerShadow[AD_LEVEL+gw2OpOffset[v][0]]&63)==expected);
            }
        }
        delete full;delete soft;delete quiet;
    }
}
int main() {
    const int rates[]={44100,49716,96000};
    for(int e=0;e<4;++e) {
        test_operator_velocity_roles(e);
        for(int bank=3;bank<=4;++bank) for(int r=0;r<3;++r) test_percussion(e,bank,rates[r]);
        for(int bank=0;bank<6;++bank)test_reset_controllers(e,bank);
    }
    // Run this executable with bounds checking enabled to cover the formerly
    // invalid LFO lookup for every melodic patch and percussion mapping.
    for(int bank=0;bank<3;++bank) {
        OPLSynth *s=new OPLSynth();s->Init(49716);s->SetBank(bank);
        for(int p=0;p<128;++p) {
            s->BoardReset();midi(*s,0xc0,p);midi(*s,0x90,60,127);render(*s,256);
        }
        for(int note=35;note<=87;++note) {
            s->BoardReset();midi(*s,0x99,note,127);render(*s,256);
        }
        delete s;
    }
    std::puts("MIDI regressions: percussion pitches, channel-local All Notes Off, master mute, controller reset and legacy LFO passed.");
}
