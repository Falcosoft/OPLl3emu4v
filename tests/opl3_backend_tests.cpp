#include <windows.h>
#include "OPLSynth.h"
#include "c_interface.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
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
static void test_super_sapi();
static void test_cqm_key_edges() {
    const int rates[]={44100,49716,96000};
    for(int r=0;r<3;++r) for(int encoding=0;encoding<2;++encoding) {
        opl3emu_context c=opl3emu_create_context(NULL);
        opl3emu_init(c,rates[r]);CHECK(opl3emu_setemulator(c,3));
        Bit8u sbi[11]={0x21,0x21,63,0,0xf0,0xf0,5,5,0,0,0};
        opl3emu_setpatch_sbi(c,5,0,sbi,sizeof(sbi));opl3emu_setbank(c,5);
        // Reset/control batches must not hide a zero-tick note. Both MIDI
        // Note Off encodings must leave a real key-on sample in the chip.
        for(int i=0;i<16;++i)opl3emu_boardreset(c);
        midi(c,0xc0,0);midi(c,0x90,69,127);
        if(encoding)midi(c,0x90,69,0);else midi(c,0x80,69);
        CHECK(audible(render(c,4096)));
        // A live CC10 pan change still uses the shared MIDI engine.
        opl3emu_boardreset(c);midi(c,0xb0,10,0);midi(c,0x90,69,127);
        render(c,512);std::vector<short> left=render(c,2048);
        int peakLeft=0,peakRight=0;
        for(unsigned i=0;i<left.size();i+=2) {
            peakLeft=(std::max)(peakLeft,std::abs(int(left[i])));
            peakRight=(std::max)(peakRight,std::abs(int(left[i+1])));
        }
        CHECK(peakLeft>64&&peakRight==0);
        opl3emu_free_context(c);
    }
}
int main() {
    CHECK(opl3emu_getemulator(NULL)==-1);
    CHECK(opl3emu_setemulator(NULL,2)==0);
    const int rates[]={44100,49716,96000};
    for(int e=0;e<4;++e) for(int r=0;r<3;++r) {
        opl3emu_context a=opl3emu_create_context(NULL),b=opl3emu_create_context(NULL);
        opl3emu_init(a,rates[r]);opl3emu_init(b,rates[r]);
        CHECK(opl3emu_getemulator(a)==0);
        CHECK(opl3emu_setemulator(a,e)&&opl3emu_setemulator(b,e));
        CHECK(!opl3emu_setemulator(a,-1)&&!opl3emu_setemulator(a,4));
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
    for (int engine=2;engine<=3;++engine) for (int bank=0;bank<3;++bank) {
        opl3emu_context stock=opl3emu_create_context(NULL);
        opl3emu_init(stock,49716);CHECK(opl3emu_setemulator(stock,engine));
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
    for(int round=0;round<3;++round) for(int e=0;e<4;++e) {
        CHECK(opl3emu_setemulator(c,e));CHECK(opl3emu_getpatch(c,0)==40);
        CHECK(opl3emu_getactivevoicecount(c)==0);
        CHECK(!audible(render(c,256))); // No frozen tails revive after switching.
        midi(c,0xc0,0);midi(c,0x90,69,127);CHECK(audible(render(c,2048)));
        midi(c,0xc0,40);
    }
    CHECK(opl3emu_setemulator(c,1));CHECK(opl3emu_getemulator(c)==1);
    CHECK(opl3emu_setemulator(c,0));CHECK(opl3emu_getemulator(c)==0);
    opl3emu_free_context(c);
    test_super_sapi();
    test_cqm_key_edges();
    std::puts("OPL3: four backends, sample rates, fragmentation, modulation and switching passed.");
}

#include "SuperSapiData.h"
static void sapi_packet(opl3emu_context c, int program, const BYTE *raw) {
    BYTE message[159]={0xf0,3,0x30,1,9}; message[5]=(BYTE)program;
    for(int i=0;i<76;++i) {message[6+2*i]=raw[i]>>4;message[7+2*i]=raw[i]&15;}
    message[158]=0xf7;opl3emu_playsysex(c,message,sizeof(message));
}
static void test_sapi_bank_switch() {
    const int rates[]={44100,49716,96000};
    for(int engine=0;engine<4;++engine) for(int r=0;r<3;++r)
    for(int source=0;source<6;++source) for(int target=3;target<=4;++target)
    for(int pending=0;pending<2;++pending) {
        if(source==target)continue;
        opl3emu_context c=opl3emu_create_context(NULL);opl3emu_init(c,rates[r]);
        CHECK(opl3emu_setemulator(c,engine));
        Bit8u sbi[11]={0x21,0x21,63,0,0xf0,0xf0,1,1,0,0,0};
        opl3emu_setpatch_sbi(c,5,0,sbi,11);opl3emu_setbank(c,source);
        // Occupy channels 6..8, whose melodic envelopes become rhythm
        // envelopes on entry to SAPI. Include writes not yet rendered.
        for(int note=60;note<69;++note)midi(c,0x90,note,127);
        if(!pending)render(c,2048);
        if(source==3||source==4) {
            midi(c,0x99,42,127);
            if(!pending)render(c,64);
        }
        midi(c,0xc0,37); // Bank selection must retain the MIDI program.
        opl3emu_setbank(c,target);CHECK(opl3emu_getbank(c)==target);
        CHECK(opl3emu_getpatch(c,0)==37);CHECK(opl3emu_getactivevoicecount(c)==0);
        const std::vector<short> stopped=render(c,4096);
        // Nuked OPL3 can retain a few DAC LSBs with idle output routes.
        // A stale full-level drum envelope produces thousands of LSBs.
        CHECK(*std::max_element(stopped.begin(),stopped.end())<=32);
        CHECK(*std::min_element(stopped.begin(),stopped.end())>=-32);
        midi(c,0x90,60,127);CHECK(audible(render(c,4096)));
        opl3emu_setbank(c,target);CHECK(opl3emu_getactivevoicecount(c)>0);
        opl3emu_free_context(c);
    }
    std::puts("Super SAPI bank changes: no stale melodic/drum envelopes or queued hits in all backends/rates.");
}
static void test_sapi_master_volume() {
    const WORD master[]={0,4,10,20};
    for(int engine=0;engine<4;++engine) for(int additive=0;additive<2;++additive)
    for(int level=0;level<4;++level) {
        opl3emu_context actual=opl3emu_create_context(NULL),reference=opl3emu_create_context(NULL);
        opl3emu_init(actual,49716);opl3emu_init(reference,49716);
        CHECK(opl3emu_setemulator(actual,engine)&&opl3emu_setemulator(reference,engine));
        BYTE raw[76]={0};
        for(int op=0;op<4;++op) {
            raw[op*14+1]=(op&1)?1:2; // Different frequencies expose modulation-depth changes.
            raw[op*14+3]=15;raw[op*14+5]=1;raw[op*14+7]=5;
            raw[op*14+8]=op==0?12:(op==1?3:63);
        }
        raw[12]=additive?0:1;
        sapi_packet(actual,0,raw);midi(actual,0xc0,0);
        midi(actual,0xb0,7,127);opl3emu_setvolume(actual,master[level]);
        midi(actual,0x90,69,127);
        // Independent legacy-SBI reference: reproduce SAPI's full-velocity
        // TL values, then let its existing carrier-only master rule apply.
        Bit8u sbi[11]={0x22,0x21,0,0,0xf0,0xf0,5,5,0,0,0};
        sbi[2]=(Bit8u)(63-((63-12)*126+1)/127);
        sbi[3]=(Bit8u)(63-((63-3)*126+1)/127);sbi[10]=(Bit8u)additive;
        opl3emu_setpatch_sbi(reference,5,0,sbi,11);opl3emu_setbank(reference,5);
        midi(reference,0xc0,0);midi(reference,0xb0,7,127);
        opl3emu_setvolume(reference,master[level]);midi(reference,0x90,69,127);
        std::vector<short> aa=render(actual,16384),bb=render(reference,16384);
        double energyA=0,energyB=0;
        for(unsigned i=4096;i<aa.size();++i) {energyA+=double(aa[i])*aa[i];energyB+=double(bb[i])*bb[i];}
        // Channel allocation can shift phase by one sample. Steady power
        // still identifies accidental attenuation of an FM modulator.
        if(energyA<energyB*0.97||energyA>energyB*1.03)
            std::fprintf(stderr,"SAPI master engine=%d additive=%d attenuation=%d power %.0f/%.0f\n",engine,additive,master[level],energyA,energyB);
        CHECK(energyA>=energyB*0.97&&energyA<=energyB*1.03);
        // Updating a held note must produce the same levels as starting at
        // that volume, and maximum attenuation must still mute completely.
        opl3emu_setvolume(actual,0);render(actual,128);
        opl3emu_setvolume(actual,master[level]);aa=render(actual,16384);
        energyA=0;
        for(unsigned i=4096;i<aa.size();++i)energyA+=double(aa[i])*aa[i];
        CHECK(energyA>=energyB*0.97&&energyA<=energyB*1.03);
        opl3emu_setvolume(actual,50);render(actual,128);
        CHECK(!audible(render(actual,512),0));
        opl3emu_free_context(actual);opl3emu_free_context(reference);
    }
    std::puts("Super SAPI master: FM modulation depth, additive outputs and mute passed in all backends.");
}
// Retain the real bank's pitch fields while using a pure carrier, so that
// the fundamental can be measured without organ harmonics or bass envelopes.
static void sapi_pitch_probe(opl3emu_context c, int program, int detune) {
    BYTE raw[76]; std::memcpy(raw,SapiFactory[program],sizeof(raw));
    std::memset(raw,0,56);
    for(int op=0;op<4;++op) {
        raw[op*14+1]=1;raw[op*14+3]=15;raw[op*14+5]=1;raw[op*14+7]=5;
        raw[op*14+8]=op==1?0:63;
    }
    raw[12]=1;raw[26]=(BYTE)detune;
    sapi_packet(c,0,raw);midi(c,0xc0,0);midi(c,0xb0,7,127);midi(c,0x90,69,127);
}
static double window_pitch(const std::vector<short>& s,int first,int end,int rate) {
    double a=0,b=0;int crossings=0;
    for(int i=first;i+1<end;++i) {
        double x=s[2*i],y=s[2*i+2];
        if(x<0&&y>=0) {b=i-x/(y-x);if(!crossings++)a=b;}
    }
    CHECK(crossings>5);return rate*(crossings-1)/(b-a);
}
static void test_sapi_pitch_fields() {
    const int programs[]={17,18,36,37}; // Zero-based: organs and both slap basses.
    for(int engine=0;engine<4;++engine) {
        for(int p=0;p<4;++p) {
            opl3emu_context c=opl3emu_create_context(NULL);opl3emu_init(c,49716);
            CHECK(opl3emu_setemulator(c,engine));
            sapi_pitch_probe(c,programs[p],(signed char)SapiFactory[programs[p]][26]);
            const std::vector<short> audio=render(c,49716*6);
            std::vector<double> hz;
            const int window=1989; // 40 ms, enough to resolve the real fast modulation.
            for(int start=4972;start+window<49716*6;start+=window)
                hz.push_back(window_pitch(audio,start,start+window,49716));
            double sum=0;for(unsigned i=0;i<hz.size();++i)sum+=hz[i];
            const double center=sum/hz.size();int cycles=0;
            for(unsigned i=1;i<hz.size();++i) if(hz[i-1]<center&&hz[i]>=center)++cycles;
            double lo=*std::min_element(hz.begin(),hz.end()),hi=*std::max_element(hz.begin(),hz.end());
            // Correct depth stays close to A440; it still modulates rapidly.
            // The reversed fields drift by many semitones and complete <1 cycle.
            CHECK(lo>433&&hi<447);CHECK(hi-lo>1);CHECK(cycles>20);
            std::printf("SAPI %d backend %d: %.2f..%.2f Hz, %d modulation cycles\n",programs[p],engine,lo,hi,cycles);
            opl3emu_free_context(c);
        }
        // Static detuning is 2 cents per signed unit, not 4 cents.
        for(int sign=-1;sign<=1;sign+=2) {
            opl3emu_context c=opl3emu_create_context(NULL);opl3emu_init(c,49716);
            CHECK(opl3emu_setemulator(c,engine));sapi_pitch_probe(c,0,sign*50);
            const std::vector<short> audio=render(c,49716);
            double hz=window_pitch(audio,4972,49716,49716);
            double expected=440*std::pow(2.0,sign/12.0);CHECK(std::fabs(hz-expected)<1);
            opl3emu_free_context(c);
        }
    }
}
// Compare the original velocity curve/flags against an independent SBI,
// with channel volume and expression applied only to output operators.
static void test_sapi_volume() {
    const int velocity[]={64,100,127,127,127,32};
    const int cc7[]={100,100,64,127,0,127};
    for(int engine=0;engine<4;++engine) for(int role=0;role<2;++role)
    for(int flags=0;flags<=6;flags+=2) for(int pair=0;pair<6;++pair)
    for(int expression=0;expression<=127;expression+=127) {
        opl3emu_context actual=opl3emu_create_context(NULL),reference=opl3emu_create_context(NULL);
        opl3emu_init(actual,49716);opl3emu_init(reference,49716);
        CHECK(opl3emu_setemulator(actual,engine)&&opl3emu_setemulator(reference,engine));
        BYTE raw[76]={0};
        for(int op=0;op<4;++op) {
            raw[op*14+1]=1;raw[op*14+3]=15;raw[op*14+5]=1;raw[op*14+7]=5;
            raw[op*14+8]=(op==(role?0:1))?0:63;
        }
        raw[12]=role?0:1;raw[16]=flags>>1;
        sapi_packet(actual,0,raw);midi(actual,0xc0,0);
        midi(actual,0xb0,7,cc7[pair]);midi(actual,0xb0,11,expression);
        midi(actual,0x90,69,velocity[pair]);
        const int effectiveVelocity=(flags&(role?4:2))?127:velocity[pair];
        int amplitude=(effectiveVelocity>>1)+63;
        int tl=63-(63*amplitude+1)/127;
        Bit8u sbi[11]={0x21,0x21,63,63,0xf0,0xf0,5,5,0,0,0};
        sbi[role?2:3]=(Bit8u)tl;sbi[10]=role?1:0;
        opl3emu_setpatch_sbi(reference,5,0,sbi,11);opl3emu_setbank(reference,5);
        midi(reference,0xc0,0);midi(reference,0xb0,7,cc7[pair]);
        midi(reference,0xb0,11,expression);midi(reference,0x90,69,127);
        std::vector<short> aa=render(actual,16384),bb=render(reference,16384);
        double energyA=0,energyB=0;
        for(unsigned i=4096;i<aa.size();++i) {energyA+=double(aa[i])*aa[i];energyB+=double(bb[i])*bb[i];}
        // Different channel slots can shift phase and quiet DAC noise. CC11
        // zero follows the legacy attenuation table, rather than a hard mute.
        double rmsA=std::sqrt(energyA/(aa.size()-4096));
        double rmsB=std::sqrt(energyB/(bb.size()-4096));
        if (std::fabs(rmsA-rmsB)>(std::max)(4.0,rmsB*0.03))
            std::fprintf(stderr,"volume engine=%d role=%d flags=%d pair=%d TL=%d power %.0f/%.0f\n",engine,role,flags,pair,tl,energyA,energyB);
        CHECK(std::fabs(rmsA-rmsB)<=(std::max)(4.0,rmsB*0.03));
        opl3emu_free_context(actual);opl3emu_free_context(reference);
    }
    std::puts("Super SAPI volume: independent carrier/modulator TL references passed in all backends.");
}
static double sapi_organ_power(int engine,int bankMode,int program,int cc7,int velocity,bool heldChange) {
    opl3emu_context c=opl3emu_create_context(NULL);opl3emu_init(c,49716);
    CHECK(opl3emu_setemulator(c,engine));
    opl3emu_setbank(c,bankMode==0?3:4);
    if(bankMode==2)sapi_packet(c,program,SapiFactory[program]);
    midi(c,0xc0,program);midi(c,0xb0,7,heldChange?127:cc7);
    midi(c,0x90,60,velocity);render(c,8192);
    if(heldChange)midi(c,0xb0,7,cc7);
    const std::vector<short> audio=render(c,16384);
    double power=0;
    for(unsigned i=4096;i<audio.size();++i)power+=double(audio[i])*audio[i];
    opl3emu_free_context(c);return power;
}
static void test_sapi_organ_volume() {
    // Stock organs: Hammond, Percussive, Rock and Church. Exercise the fixed
    // 4-op set, default 2-op set, and original 4-op instrument downloads.
    for(int engine=0;engine<4;++engine)for(int mode=0;mode<3;++mode)
    for(int program=16;program<=19;++program) {
        const double full=sapi_organ_power(engine,mode,program,127,127,false);
        const double held=sapi_organ_power(engine,mode,program,0,127,true);
        const double initial=sapi_organ_power(engine,mode,program,0,127,false);
        const double soft=sapi_organ_power(engine,mode,program,127,32,false);
        CHECK(full>0);
        if(held>=full*0.8||initial>=full*0.8)
            std::fprintf(stderr,"organ CC7 engine=%d mode=%d program=%d power %.0f/%.0f/%.0f\n",engine,mode,program,full,held,initial);
        CHECK(held<full*0.8);CHECK(initial<full*0.8);
        if(mode==1)CHECK(soft<full*0.8); // The 2-op set has no bypass flags.
        else if(program==16||program==19)CHECK(soft==full);
        // Percussive/Rock organ carriers ignore velocity; their unflagged
        // first-layer modulators can still change the timbre slightly.
    }
    std::puts("Super SAPI organs: CC7 sensitivity and patch-defined velocity behavior passed in all backends/banks.");
}
static void test_sapi_two_op_default() {
    BYTE bank[128*76],expected[128*76];
    for(int engine=0;engine<4;++engine) {
        opl3emu_context a=opl3emu_create_context(NULL),b=opl3emu_create_context(NULL);
        opl3emu_init(a,49716);opl3emu_init(b,49716);
        CHECK(opl3emu_setemulator(a,engine)&&opl3emu_setemulator(b,engine));
        opl3emu_setbank(a,4);
        CHECK(opl3emu_get_sapibank(a,bank,sizeof(bank))==0);
        for(int p=0;p<128;++p) sapi_packet(b,p,SapiTwoOp[p]);
        CHECK(opl3emu_getbank(b)==4);
        // The default must sound exactly like uploading the original 2-op set.
        for(int p=0;p<128;++p) {
            opl3emu_boardreset(a);opl3emu_boardreset(b);
            midi(a,0xc0,p);midi(b,0xc0,p);
            midi(a,0x90,60,127);midi(b,0x90,60,127);
            CHECK(opl3emu_getactivevoicecount(a)==1);
            CHECK(render(a,8192)==render(b,8192));
        }
        // Compare percussion with identical chip histories in fresh contexts.
        opl3emu_free_context(a);opl3emu_free_context(b);
        a=opl3emu_create_context(NULL);b=opl3emu_create_context(NULL);
        opl3emu_init(a,49716);opl3emu_init(b,49716);
        CHECK(opl3emu_setemulator(a,engine)&&opl3emu_setemulator(b,engine));
        opl3emu_setbank(a,3);opl3emu_setbank(b,4);
        for(int note=35;note<=81;++note) {
            opl3emu_boardreset(a);opl3emu_boardreset(b);
            midi(a,0x99,note,127);midi(b,0x99,note,127);
            // DOSBox rhythm noise uses the process-wide C random generator.
            std::srand(1);const std::vector<short> da=render(a,8192);
            std::srand(1);const std::vector<short> db=render(b,8192);
            CHECK(da==db);
        }
        // One valid upload selects bank 4 and replaces only its addressed program.
        sapi_packet(a,0,SapiFactory[0]);CHECK(opl3emu_getbank(a)==4);
        CHECK(opl3emu_get_sapibank(a,bank,sizeof(bank))==sizeof(bank));
        std::memcpy(expected,SapiTwoOp,sizeof(expected));
        std::memcpy(expected,SapiFactory[0],76);
        CHECK(!std::memcmp(bank,expected,sizeof(bank)));
        CHECK(opl3emu_get_sapibank(b,bank,sizeof(bank))==0);
        opl3emu_setbank(a,3);opl3emu_setbank(a,4);
        CHECK(opl3emu_get_sapibank(a,bank,sizeof(bank))==sizeof(bank));
        CHECK(!std::memcmp(bank,expected,sizeof(bank)));
        // Explicit reset clears uploads, retains bank selection, and restores 2-op.
        CHECK(opl3emu_set_sapibank(a,NULL,0));CHECK(opl3emu_getbank(a)==4);
        CHECK(opl3emu_get_sapibank(a,bank,sizeof(bank))==0);
        opl3emu_init(a,44100);opl3emu_init(b,44100);
        opl3emu_setbank(a,4);opl3emu_setbank(b,4);
        midi(a,0xc0,0);midi(b,0xc0,0);midi(a,0x90,60,127);midi(b,0x90,60,127);
        CHECK(opl3emu_getactivevoicecount(a)==1);
        CHECK(render(a,8192)==render(b,8192));
        // Bank-state import/export also accepts a fully uploaded 4-op set.
        CHECK(opl3emu_set_sapibank(a,(const BYTE *)SapiFactory,sizeof(bank)));
        CHECK(opl3emu_get_sapibank(a,bank,sizeof(bank))==sizeof(bank));
        CHECK(!std::memcmp(bank,SapiFactory,sizeof(bank)));
        opl3emu_boardreset(a);midi(a,0xc0,0);midi(a,0x90,60,127);
        CHECK(opl3emu_getactivevoicecount(a)==2);
        opl3emu_init(a,96000);opl3emu_setbank(a,4);
        CHECK(opl3emu_get_sapibank(a,bank,sizeof(bank))==sizeof(bank));
        CHECK(!std::memcmp(bank,SapiFactory,sizeof(bank)));
        opl3emu_free_context(a);opl3emu_free_context(b);
    }
    std::puts("Super SAPI: 2-op defaults, percussion, partial uploads, reset and bank-state transfer passed.");
}
static void test_super_sapi() {
    test_sapi_bank_switch();
    test_sapi_master_volume();
    test_sapi_organ_volume();
    test_sapi_two_op_default();
    test_sapi_volume();
    test_sapi_pitch_fields();
    BYTE bank[128*76];
    CHECK(opl3emu_get_sapibank(NULL,bank,sizeof(bank))==0);
    CHECK(!opl3emu_set_sapibank(NULL,bank,sizeof(bank)));
    for(int engine=0;engine<4;++engine) {
        opl3emu_context a=opl3emu_create_context(NULL),b=opl3emu_create_context(NULL);
        opl3emu_init(a,49716);opl3emu_init(b,49716);
        CHECK(opl3emu_setemulator(a,engine)&&opl3emu_setemulator(b,engine));
        opl3emu_setbank(a,3);
        CHECK(opl3emu_get_sapibank(a,bank,sizeof(bank))==0);
        for(int p=0;p<128;++p) sapi_packet(b,p,SapiFactory[p]);
        CHECK(opl3emu_getbank(b)==4);
        CHECK(opl3emu_get_sapibank(b,bank,sizeof(bank))==sizeof(bank));
        CHECK(!std::memcmp(bank,SapiFactory,sizeof(bank)));
        for(int p=0;p<128;++p) {
            opl3emu_boardreset(a);opl3emu_boardreset(b);
            midi(a,0xc0,p);midi(b,0xc0,p);midi(a,0x90,60,127);midi(b,0x90,60,127);
            std::vector<short> sa=render(a,8192),sb=render(b,8192);
            CHECK(sa==sb);
            if(!audible(sa,0)) {
                // A clean envelope reset exposes the genuine slow attack of
                // patches such as Seashore, instead of a previous note's tail.
                sa=render(a,49716*2);sb=render(b,49716*2);
                CHECK(sa==sb);
            }
            CHECK(audible(sa,0));
        }
        for(int note=35;note<=81;++note) {
            opl3emu_boardreset(a);midi(a,0x99,note,127);CHECK(audible(render(a,8192),0));
        }
        // A shared rhythm voice must retrigger even without an intervening
        // MIDI Note Off, and zero-tick Note On/Off must reach the chip.
        opl3emu_boardreset(a);midi(a,0x99,42,127);render(a,49716);
        midi(a,0x99,42,127);CHECK(audible(render(a,8192),0));
        opl3emu_boardreset(a);midi(a,0x99,42,127);midi(a,0x89,42);
        CHECK(audible(render(a,8192),0));
        opl3emu_boardreset(a);midi(a,0xc0,0);midi(a,0x90,60,127);
        CHECK(opl3emu_getactivevoicecount(a)==2);
        midi(a,0xb0,64,127);midi(a,0x80,60);CHECK(opl3emu_getactivevoicecount(a)==2);
        midi(a,0xb0,64,0);CHECK(opl3emu_getactivevoicecount(a)==0);
        midi(a,0x90,60,127);midi(a,0xb0,120,0);CHECK(opl3emu_getactivevoicecount(a)==0);
        // Invalid packets must not change the selected bank or existing instruments.
        BYTE invalid[159]={0xf0,3,0x30,1,9};invalid[158]=0xf7;invalid[6]=16;
        opl3emu_playsysex(a,invalid,sizeof(invalid));CHECK(opl3emu_getbank(a)==3);
        opl3emu_playsysex(a,NULL,0);opl3emu_playsysex(a,invalid,1);
        CHECK(opl3emu_get_sapibank(a,bank,sizeof(bank))==0);
        // A 2-op upload silences both second-layer operators.
        BYTE raw[76];std::memcpy(raw,SapiFactory[0],76);raw[36]=63;raw[50]=63;
        sapi_packet(a,0,raw);midi(a,0xc0,0);midi(a,0x90,60,127);
        CHECK(opl3emu_getactivevoicecount(a)==1);
        CHECK(opl3emu_get_sapibank(a,bank,sizeof(bank))==sizeof(bank));
        CHECK(std::memcmp(bank,SapiFactory,sizeof(bank))!=0);
        CHECK(opl3emu_get_sapibank(b,bank,sizeof(bank))==sizeof(bank));
        CHECK(!std::memcmp(bank,SapiFactory,sizeof(bank))); // No cross-instance mutation.
        opl3emu_init(b,44100);CHECK(opl3emu_get_sapibank(b,bank,sizeof(bank))==sizeof(bank));
        CHECK(!std::memcmp(bank,SapiFactory,sizeof(bank)));
        CHECK(!opl3emu_set_sapibank(b,bank,sizeof(bank)-1));
        CHECK(opl3emu_set_sapibank(b,NULL,0));CHECK(opl3emu_get_sapibank(b,bank,sizeof(bank))==0);
        opl3emu_free_context(a);opl3emu_free_context(b);
    }
    std::puts("Super SAPI: factory/upload equivalence, drums, layers, sustain, isolation and validation passed.");
}
