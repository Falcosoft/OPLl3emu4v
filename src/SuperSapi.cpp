// Voyetra Super SAPI bank support for the OPL3 MIDI wrapper.
// Local implementation based on inspection of the supplied Windows driver.
// Original Super SAPI velocity curve and bypass flags.
// CC7/CC11/master use the traditional-bank attenuation on output operators only.
#include <math.h>
#include "OPLSynth.h"
#include "SuperSapiData.h"

void OPLSynth::DecodeSapi(const BYTE *raw, BYTE *packed) {
    static const BYTE offset[14] = {1,0,4,2,3,0,2,3,1,0,0,0,4,4};
    static const BYTE shift[14] = {6,0,1,4,4,5,0,0,0,7,6,4,0,5};
    static const BYTE mask[14] = {3,15,7,15,15,1,15,15,63,1,1,1,1,7};
    static const BYTE start[4] = {0,5,11,16};
    memset(packed, 0, 26);
    for (int op = 0; op < 4; ++op)
        for (int f = 0; f < 14; ++f)
            packed[start[op]+offset[f]] |= (raw[op*14+f]&mask[f]) << shift[f];
    packed[10] = raw[26]; packed[21] = raw[54];
    memcpy(packed+22, raw+72, 4);
}

int OPLSynth::GetSapiBank(BYTE *data, int length) const {
    if (!sapiUploaded) return 0;
    if (data && length >= (int)sizeof(sapiBank)) memcpy(data, sapiBank, sizeof(sapiBank));
    return sizeof(sapiBank);
}
bool OPLSynth::SetSapiBank(const BYTE *data, int length) {
    if (!data && length == 0) {
        memcpy(sapiBank, SapiTwoOp, sizeof(sapiBank)); sapiUploaded = false; return true;
    }
    if (!data || length != sizeof(sapiBank)) return false;
    memcpy(sapiBank, data, sizeof(sapiBank)); sapiUploaded = true; return true;
}
bool OPLSynth::SapiUpload(const BYTE *data, DWORD length) {
    // F0 03 30 01 09 program <76 high/low-nibble byte pairs> F7.
    // Validate the entire packet before changing any instrument or bank selection.
    static const BYTE header[5] = {0xf0,3,0x30,1,9};
    if (length != 159 || memcmp(data,header,5) || data[158] != 0xf7 || data[5] >= 128) return false;
    BYTE raw[76];
    for (int i = 0; i < 76; ++i) {
        if (data[6+i*2] > 15 || data[7+i*2] > 15) return false;
        raw[i] = (data[6+i*2]<<4)|data[7+i*2];
    }
    memcpy(sapiBank[data[5]], raw, sizeof(raw)); sapiUploaded = true;
    if (selectedBank != 4) SetBank(4);
    return true;
}
void OPLSynth::SapiRelease(int v, bool hard) {
    if (v < 0 || v >= NUM2VOICES) return;
    int reg = v < 9 ? v : v+0x100-9;
    Write(AD_BLOCK+reg, m_Voice[v].bBlock[0]&31);
    m_Voice[v].bOn = m_Voice[v].bSusHeld = 0;
    m_Voice[v].bBlock[0] &= 31;
    if (hard) {
        // Maximum TL alone does not guarantee silence on every core.
        Write(AD_FEEDBACK+reg,registerShadow[AD_FEEDBACK+reg]&0xcf);
        for (int op = 0; op < 2; ++op) Write(AD_LEVEL+gw2OpOffset[v][op],63);
        memset(&m_Voice[v],0,sizeof(m_Voice[v])); m_Voice[v].bChannel = 0xff;
        sapiVoice[v].group = 0;
    }
}
void OPLSynth::SapiSilence() {
    for (int v = 0; v < NUM2VOICES; ++v) if (v < 6 || v > 8) SapiRelease(v,true);
    sapiRhythmBits = sapiRhythmPending = sapiRhythmRelease = 0; sapiRhythmDelay = 0;
    memset(sapiDrumVelocity,0,sizeof(sapiDrumVelocity));
    Write(AD_DRUM,0xe0);
}
void OPLSynth::SapiDrumsOff(BYTE channel) {
    // Hardware rhythm voices are not present in the melodic voice array.
    // Cancel queued edges too, so All Notes Off cannot start a pending hit.
    for (int d = 0; d < 5; ++d) if (sapiDrumChannel[d] == channel) {
        BYTE bit = (BYTE)(0x10 >> d);
        sapiRhythmBits &= ~bit; sapiRhythmPending &= ~bit; sapiRhythmRelease &= ~bit;
        sapiDrumVelocity[d] = 0;
    }
    Write(AD_DRUM,0xe0|sapiRhythmBits);
}
void OPLSynth::SapiRhythmRouting() {
    // TL=63 still produces a small signal. Use the OPL3 output enables for
    // master mute, including release tails and shared rhythm operators.
    BYTE mask = (m_wSynthAttenL <= 31 ? 0x10 : 0) | (m_wSynthAttenR <= 31 ? 0x20 : 0);
    for (int c = 6; c <= 8; ++c) {
        BYTE value = (registerShadow[AD_FEEDBACK+c]&0xcf)|mask;
        if (registerShadow[AD_FEEDBACK+c] != value) Write(AD_FEEDBACK+c,value);
    }
}
void OPLSynth::SapiSetupRhythm() {
    // A key-off or TL=63 does not erase the previous envelope. Restoring
    // drum TLs on channels 6..8 would expose a melodic release as a loud hit.
    // Reset the selected renderer (including pending writes/resampling),
    // then restore the stopped register image without changing MIDI state.
    if (emulator == 0) dosbox_Miniport.adlib_init(sampleRate);
    else if (emulator == 1) OPL3_Reset(&nuked_Miniport, sampleRate);
    else if (emulator == 2) ResetESFMu();
    else ResetCQM();
    RestoreRegisters();
    // The original Super SAPI bank uses OPL rhythm channels 6/7/8 for its
    // bass drum, snare and cymbals, and melodic patches for the other GM drums.
    static const BYTE slot[6] = {0x15,0x11,0x12,0x10,0x13,0x14};
    static const WORD reg[4] = {0x20,0x40,0x60,0x80};
    sapiRhythmBits = sapiRhythmPending = sapiRhythmRelease = 0; sapiRhythmDelay = 0;
    memset(sapiDrumVelocity,0,sizeof(sapiDrumVelocity));
    Write(AD_DRUM,0xe0);
    for (int op = 0; op < 6; ++op) {
        for (int f = 0; f < 4; ++f) Write(reg[f]+slot[op],SapiRhythmOperators[op][f]);
        Write(AD_WAVE+slot[op],SapiRhythmOperators[op][4]>>5);
    }
    // Match hardware snare release to decay (8): short MIDI gates must not
    // switch the still-loud hit into the original slower release (5).
    Write(AD_SR+0x14,0xb8);
    Write(AD_FEEDBACK+6,((SapiRhythmOperators[3][4]^1)&15)|0x30);
    Write(AD_FEEDBACK+7,0x30); Write(AD_FEEDBACK+8,0x30);
    // Driver rhythm seeds 31/24 are internal notes (MIDI minus 12).
    // The bass-drum seed 48 already comes from the MIDI-note path.
    const int note[3] = {48,43,36};
    for (int c = 0; c < 3; ++c) {
        WORD f = MIDINote2FNum(note[c],9,0);
        Write(AD_FNUMBER+6+c,f&255); Write(AD_BLOCK+6+c,f>>8);
    }
    SapiRhythmRouting();
}
void OPLSynth::SapiRhythmVolume(int drum) {
    static const BYTE op[5] = {4,5,2,0,1};
    static const BYTE slot[5] = {0x13,0x14,0x12,0x15,0x11};
    BYTE channel = sapiDrumChannel[drum]; if (channel >= 16) return;
    // Preserve the driver's velocity response at full channel/expression
    // level, then apply CC7/CC11/master separately to the audible operator.
    int amplitude = (sapiDrumVelocity[drum]>>1)+63;
    int orig = SapiRhythmOperators[op[drum]][1];
    BYTE velocityLevel = (BYTE)(63-((63-(orig&63))*amplitude+1)/127);
    int attenuation = CalcVolume(velocityLevel,channel,127,1,4);
    Write(AD_LEVEL+slot[drum],(orig&192)|attenuation);
}
void OPLSynth::SapiVolume(BYTE channel) {
    SapiRhythmRouting();
    for (int v = 0; v < NUM2VOICES; ++v) {
        if (!sapiVoice[v].group || m_Voice[v].bChannel >= 16 ||
            (channel != 0xff && m_Voice[v].bChannel != channel)) continue;
        const SapiVoice &sv = sapiVoice[v]; BYTE ch = m_Voice[v].bChannel;
        for (int op = 0; op < 2; ++op) {
            // Both operator flags are stored in the carrier record. Bypass
            // only velocity for a flagged operator; CC7/CC11 remain effective.
            int velocity = m_Voice[v].bVelocity;
            if (sv.packed[9] & (op ? 2 : 4)) velocity = 127;
            // Keep the original velocity curve with CC7/CC11 at full level.
            // The experiment restores 100% of the old CC7/CC11 effect on modulators.
            int amplitude = (velocity>>1)+63;
            int orig = sv.patch.op[op].bAt40;
            BYTE velocityLevel = (BYTE)(63-((63-(orig&63))*amplitude+1)/127);
            // A velocity of 127 adds zero legacy velocity attenuation here:
            // only CC7/CC11/master are added, and only on audible outputs.
            BYTE mode = (BYTE)((sv.patch.bAtC0[0]&1)*2+4);
            int attenuation = CalcVolume(velocityLevel,ch,127,(BYTE)op,mode);
            if (mode == 4 && op == 0) {
                // Restore the original CC7/CC11 law on FM modulators.
                // Master attenuation remains confined to audible outputs.
                int oldAmplitude = ((velocity>>1)+(m_curVol[ch]>>1))*m_iExpThres[ch]/127;
                int oldLevel = 63-((63-(orig&63))*oldAmplitude+1)/127;
                attenuation = oldLevel;
            }
            Write(AD_LEVEL+gw2OpOffset[v][op],(orig&192)|attenuation);
        }
        Write(AD_FEEDBACK+(v<9?v:v+0x100-9),sv.patch.bAtC0[0]&CalcStereoMask(ch));
    }
    for (int d = 0; d < 5; ++d)
        if (sapiDrumVelocity[d] && (channel == 0xff || sapiDrumChannel[d] == channel)) SapiRhythmVolume(d);
}
void OPLSynth::SapiPitch(int v) {
    if (!sapiVoice[v].group || m_Voice[v].bChannel >= 16) return;
    SapiVoice &sv = sapiVoice[v];
    int wave = (short)sv.phase;
    switch (sv.flags&6) {
    case 0:
        if (sv.mode&2) { wave = (short)(sv.phase+0x4000); if (wave < 0) wave = ~wave; wave -= 0x4000; }
        else if (wave < 0) wave = ~wave;
        break;
    case 2: wave = (unsigned short)(-wave); wave >>= 1; break;
    case 4: wave = sv.phase>>1; break;
    case 6: wave = ((-wave)&0x8000)-1; break;
    }
    if (sv.flags&1) wave = -wave;
    BYTE ch = m_Voice[v].bChannel;
    // CS:1329..133E adds signed detune in the high word before >>4.
    // The result is in units of 8192 per 1/25 semitone: 2 cents/detune unit.
    double note = sv.pitchNote + sv.detune/50.0 + wave*(double)sv.depth/(16.0*8192.0*25.0);
    // Keep the existing optional MIDI modulation behavior, evaluated at the control rate.
    long wheel = (long)floor(0.5 + m_bModWheel[ch]*32*sin(LFOConst*m_dwCurSample));
    if (note < 0) note = 0; if (note > 127) note = 127;
    WORD f = MIDINote2FNum(note,ch,wheel);
    BYTE block = (f>>8) | (((m_Voice[v].bOn || m_Voice[v].bSusHeld) && sv.gate) ? 0x20 : 0);
    int reg = v<9?v:v+0x100-9;
    if (registerShadow[AD_FNUMBER+reg] != (BYTE)f) Write(AD_FNUMBER+reg,(BYTE)f);
    if (registerShadow[AD_BLOCK+reg] != block) Write(AD_BLOCK+reg,block);
    m_Voice[v].bBlock[0] = block;
}
void OPLSynth::SapiStart(BYTE note, BYTE channel, BYTE velocity, const BYTE *packed, int layer, DWORD group) {
    // Allocate whole notes. Reclaim both layers of a stolen note together.
    int chosen = -1, sustained = -1, own = -1;
    DWORD oldest = 0xffffffff, oldestSustained = 0xffffffff, oldestOwn = 0xffffffff;
    DWORD ownGroups[NUM2VOICES]; int ownCount = 0; bool freeSlot = false;
    for (int v = 0; v < NUM2VOICES; ++v) {
        if (v>=6 && v<=8) continue;
        if (sapiVoice[v].group == group) continue;
        if (!m_Voice[v].bOn && !m_Voice[v].bSusHeld) { chosen=v; freeSlot=true; break; }
        if (m_Voice[v].dwTime < oldest) { oldest=m_Voice[v].dwTime; chosen=v; }
        if (!m_Voice[v].bOn && m_Voice[v].bSusHeld && m_Voice[v].dwTime < oldestSustained) {
            oldestSustained=m_Voice[v].dwTime; sustained=v;
        }
        if (m_Voice[v].bChannel == channel) {
            bool seen = false;
            for(int i=0;i<ownCount;++i)if(ownGroups[i]==sapiVoice[v].group)seen=true;
            if(!seen)ownGroups[ownCount++]=sapiVoice[v].group;
            if(m_Voice[v].dwTime<oldestOwn) {oldestOwn=m_Voice[v].dwTime;own=v;}
        }
    }
    if(!freeSlot) {
        if(sustained>=0)chosen=sustained;
        else if(own>=0&&ownCount>3)chosen=own;
    }
    if (chosen < 0) return;
    DWORD victim = sapiVoice[chosen].group;
    if (victim) for (int v = 0; v < NUM2VOICES; ++v)
        if (sapiVoice[v].group == victim) SapiRelease(v,true);
    SapiVoice &sv = sapiVoice[chosen]; memset(&sv,0,sizeof(sv));
    sv.group=group; sv.pitchNote=note; sv.gate=1; memcpy(sv.packed,packed+layer*11,11);
    sv.detune=(signed char)packed[layer*11+10];
    sv.flags=packed[22]&15; sv.mode=(packed[22]>>(4+layer*2))&3;
    // Driver CS:0BDA maps byte 23 through the depth table; bytes 24/25
    // are the 16-bit phase increment (CS:0BE6), applied every 10 ms.
    sv.depth=SapiModDepthTable[packed[23]&127];
    sv.speed=(WORD)(packed[24]|(packed[25]<<8));
    if (sv.flags&8) for (int other=0; other<NUM2VOICES; ++other) {
        if(other!=chosen && sapiVoice[other].group && m_Voice[other].bChannel==channel) {
            sv.phase=sapiVoice[other].phase; break;
        }
    }
    for (int op = 0; op < 2; ++op) {
        const BYTE *p=packed+layer*11+op*5;
        sv.patch.op[op].bAt20=p[0]; sv.patch.op[op].bAt40=p[1];
        sv.patch.op[op].bAt60=p[2]; sv.patch.op[op].bAt80=p[3]; sv.patch.op[op].bAtE0=p[4]>>5;
    }
    sv.patch.bAtC0[0]=((packed[layer*11+4]^1)&15)|0x30;
    voiceStruct &mv=m_Voice[chosen]; memset(&mv,0,sizeof(mv));
    mv.bChannel=channel;mv.bNote=note;mv.bVelocity=velocity;mv.bPatch=m_bPatch[channel];
    mv.dwTime=m_dwCurTime++;mv.bOn=1;
    noteStruct start=sv.patch;
    // Program the chip while silent, then apply the complete layer pitch and levels.
    WORD f=MIDINote2FNum(note+sv.detune/50.0,channel,0);
    start.bAtA0[0]=(BYTE)f;start.bAtB0[0]=(f>>8)|0x20;
    for(int op=0;op<2;++op) start.op[op].bAt40=(start.op[op].bAt40&192)|63;
    FMNote(chosen,&start); SapiPitch(chosen); SapiVolume(channel);
}
void OPLSynth::SapiNote(BYTE note, BYTE channel, BYTE velocity, bool on) {
    bool drum=((1<<channel)&m_DRUMCHANNEL)!=0;
    if (!on) {
        if (drum) {
            for(int d=0;d<5;++d) if(sapiDrumChannel[d]==channel && sapiDrumKey[d]==note) {
                if (sapiRhythmPending & (0x10>>d)) sapiRhythmRelease |= 0x10>>d;
                else {sapiRhythmBits &= ~(0x10>>d); sapiDrumVelocity[d]=0;}
            }
            Write(AD_DRUM,0xe0|sapiRhythmBits);
        }
        DWORD group=0;
        for(int v=0;v<NUM2VOICES;++v) if(m_Voice[v].bChannel==channel && m_Voice[v].bNote==note && m_Voice[v].bOn) {
            group=sapiVoice[v].group;break;
        }
        if(group) for(int v=0;v<NUM2VOICES;++v) if(sapiVoice[v].group==group) {
            if(m_bSustain[channel] && !drum) {m_Voice[v].bSusHeld=1; m_Voice[v].bOn=0;}
            else SapiRelease(v,false);
        }
        return;
    }
    BYTE packed[26];
    if(drum) {
        if(note<35 || note>81) return;
        int type=SapiDrumMap[note-35];
        if(type>=15 && type<=19) {
            int d=type-15;sapiDrumChannel[d]=channel;sapiDrumKey[d]=note;sapiDrumVelocity[d]=velocity;
            sapiRhythmBits &= ~(0x10>>d);Write(AD_DRUM,0xe0|sapiRhythmBits);
            SapiRhythmVolume(d);
            // Preserve an off interval in the audio stream before retriggering
            // a hardware rhythm voice, including at a shared MIDI tick.
            sapiRhythmPending |= 0x10>>d; sapiRhythmRelease &= ~(0x10>>d);
            sapiRhythmDelay=(sampleRate+49715)/49716+1; return;
        }
        // Non-rhythm GM drums are single 2-op voices with their own fixed pitch.
        const BYTE *p=SapiDrums[note-35];memset(packed,0,sizeof(packed));memcpy(packed,p,10);
        packed[22]=p[11];packed[24]=p[13];packed[25]=p[14];
        // Prevent short MIDI gates from exposing a slower carrier release.
        // Cowbell, low bongo, open/low conga, both agogos and mute triangle.
        switch (note) {
            case 56: case 61: case 63: case 64: case 67: case 68: case 80:
                packed[8] = (BYTE)((packed[8]&0xf0)|(packed[7]&0x0f));
                break;
        }
        DWORD group=++sapiNextGroup;if(!group)group=++sapiNextGroup;
        SapiStart(note,channel,velocity,packed,0,group);
        // Retain the MIDI key for Note Off while playing the driver's fixed pitch.
        for(int v=0;v<NUM2VOICES;++v) if(sapiVoice[v].group==group) {
            sapiVoice[v].detune=0;
            // Driver percussion-pitch table is separate from the instrument records.
            sapiVoice[v].pitchNote=SapiDrumPitch[note-35];
            SapiPitch(v);
        }
        return;
    }
    DecodeSapi(selectedBank==3?SapiFactory[m_bPatch[channel]]:sapiBank[m_bPatch[channel]],packed);
    DWORD group=++sapiNextGroup;if(!group)group=++sapiNextGroup;
    SapiStart(note,channel,velocity,packed,0,group);
    // Both second-layer operator levels at 63 is the driver's 2-op marker.
    if((packed[12]&packed[17]&63)!=63) SapiStart(note,channel,velocity,packed,1,group);
}
void OPLSynth::SapiRender(short *out, int frames) {
    // The driver requests a periodic 10 ms multimedia timer (CS:0646).
    // Preserve this bounded control rate without per-sample MIDI/LFO rendering.
    while(frames>0) {
        if (sapiRhythmDelay<=0) {
            if (sapiRhythmPending) {
                sapiRhythmBits |= sapiRhythmPending; sapiRhythmPending=0;
                Write(AD_DRUM,0xe0|sapiRhythmBits);
                if (sapiRhythmRelease) sapiRhythmDelay=(sampleRate+49715)/49716+1;
            } else if (sapiRhythmRelease) {
                sapiRhythmBits &= ~sapiRhythmRelease;
                for(int d=0;d<5;++d) if(sapiRhythmRelease&(0x10>>d)) sapiDrumVelocity[d]=0;
                sapiRhythmRelease=0; Write(AD_DRUM,0xe0|sapiRhythmBits);
            }
        }
        if(sapiControlLeft<=0) {
            sapiControlLeft=sampleRate/100;if(sapiControlLeft<1)sapiControlLeft=1;
            for(int v=0;v<NUM2VOICES;++v) if(sapiVoice[v].group) {
                SapiVoice &sv=sapiVoice[v];
                WORD previous=sv.phase;
                if(sv.mode) sv.phase=(WORD)(sv.phase+sv.speed);
                if((short)previous<0 && (short)sv.phase>=0) {
                    if(sv.mode==1) {sv.mode=0;sv.phase=0;}
                    else if(sv.mode==3 && (m_Voice[v].bOn || m_Voice[v].bSusHeld)) {
                        sv.gate = !sv.gate;
                    }
                }
                SapiPitch(v);
            }
        }
        int n=frames<sapiControlLeft?frames:sapiControlLeft;
        if (sapiRhythmDelay>0 && n>sapiRhythmDelay) n=sapiRhythmDelay;
        Generate(out,n);m_dwCurSample+=n;out+=n*2;frames-=n;sapiControlLeft-=n;
        if(sapiRhythmDelay>0)sapiRhythmDelay-=n;
    }
}
