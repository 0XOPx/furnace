#include "smoreMasterSystemII.h"
#include "../engine.h"
#include <math.h>

const char* regCheatSheetSMoreMasterSystemII[]={
  "Square 1 Period Low","00",
  "Square 1 Period High","01",
  "Square 2 Period Low","02",
  "Square 2 Period High","03",
  "Square 3 Period Low","04",
  "Square 3 Period High","05",
  "Square 1 Volume","06",
  "Square 2 Volume","07",
  "Square 3 Volume","08",
  "Noise Control","09",
  "Noise 1 Volume","0A",
  "Noise 2 Volume","0B",
  "PCM 1 Rate Low","0C",
  "PCM 1 Rate High","0D",
  "PCM 1 Volume","0E",
  "PCM 2 Volume","0F",
  "PCM 1 Data","10",
  "PCM 2 Data","11",
  "Master Control","12",
  NULL
};

void DivPlatformSMoreMasterSystemII::writeReg(unsigned int addr, unsigned char val) {
  if (addr>=sizeof(regPool)) return;
  regPool[addr]=val;
  if (!skipRegisterWrites && dumpWrites) addWrite(addr,val);
}

const char** DivPlatformSMoreMasterSystemII::getRegisterSheet() {
  return regCheatSheetSMoreMasterSystemII;
}

void DivPlatformSMoreMasterSystemII::acquire(short** buf, size_t len) {
  std::vector<short> pcmLeft(len);
  std::vector<short> pcmRight(len);
  short* pcmBuffers[2]={pcmLeft.data(),pcmRight.data()};
  pcm.acquire(pcmBuffers,len);
  for (int i=0;i<5;i++) oscBuf[i]->begin(len);
  for (size_t s=0;s<len;s++) {
    int mixL=pcmLeft[s];
    int mixR=pcmRight[s];
    int sample=0;
    for (int i=0;i<3;i++) {
      if (!chan[i].active || isMuted[i]) {
        oscBuf[i]->putSample(s,0);
        continue;
      }
      double hz=(double)chipClock/(16.0*(double)(chan[i].freq+1));
      phase[i]+=hz/(double)rate;
      phase[i]-=floor(phase[i]);
      sample=(phase[i]<0.5?1:-1)*chan[i].outVol*900;
      mixL+=sample;
      mixR+=sample;
      oscBuf[i]->putSample(s,sample);
    }
    double noiseHz=(double)chipClock/(16.0*(double)(chan[3].freq+1));
    noisePhase+=noiseHz/(double)rate;
    while (noisePhase>=1.0) {
      noisePhase-=1.0;
      unsigned int bit=(noiseLfsr^(noiseLfsr>>1))&1;
      noiseLfsr=(noiseLfsr>>1)|(bit<<14);
    }
    for (int i=3;i<5;i++) {
      sample=(!chan[i].active || isMuted[i])?0:((noiseLfsr&1)?1:-1)*chan[i].outVol*900;
      mixL+=sample;
      mixR+=sample;
      oscBuf[i]->putSample(s,sample);
    }
    if (mixL<-32768) mixL=-32768;
    if (mixL>32767) mixL=32767;
    if (mixR<-32768) mixR=-32768;
    if (mixR>32767) mixR=32767;
    buf[0][s]=(short)mixL;
    buf[1][s]=(short)mixR;
  }
  for (int i=0;i<5;i++) oscBuf[i]->end(len);
}

void DivPlatformSMoreMasterSystemII::tick(bool sysTick) {
  for (int i=0;i<5;i++) {
    chan[i].std.next();
    if (chan[i].std.vol.had) {
      chan[i].outVol=VOL_SCALE_LOG(chan[i].std.vol.val,chan[i].vol,15);
      CLAMP_VAR(chan[i].outVol,0,15);
      writeReg((i<3)?6+i:0x0a+i-3,(unsigned char)(isMuted[i]?0:chan[i].outVol));
    }
    if (NEW_ARP_STRAT) {
      chan[i].handleArp();
    } else if (chan[i].std.arp.had && !chan[i].rawFreq && !chan[i].inPorta) {
      chan[i].baseFreq=chan[i].calcBaseFreq(parent->calcArp(chan[i].note,chan[i].std.arp.val));
      chan[i].freqChanged=true;
    }
    if (chan[i].std.pitch.had) {
      if (chan[i].std.pitch.mode) {
        chan[i].pitch2+=chan[i].std.pitch.val;
        CLAMP_VAR(chan[i].pitch2,-32768,32767);
      } else {
        chan[i].pitch2=chan[i].std.pitch.val;
      }
      chan[i].freqChanged=true;
    }
    if (chan[i].freqChanged || chan[i].keyOn || chan[i].keyOff) {
      chan[i].freq=chan[i].calcFreq();
      if (chan[i].freq<0) chan[i].freq=0;
      if (chan[i].freq>0x0fff) chan[i].freq=0x0fff;
      if (i<3) {
        writeReg(i*2,(unsigned char)(chan[i].freq&0xff));
        writeReg(i*2+1,(unsigned char)((chan[i].freq>>8)&0x0f));
      }
      if (i==3) {
        writeReg(0x09,(unsigned char)(chan[i].freq&0xff));
      }
      if (chan[i].keyOn) {
        chan[i].keyOn=false;
        chan[i].keyOff=false;
      }
      if (chan[i].keyOff) {
        chan[i].keyOff=false;
      }
      chan[i].freqChanged=false;
    }
  }
  pcm.tick(sysTick);
}

int DivPlatformSMoreMasterSystemII::dispatch(DivCommand c) {
  if (c.chan>=7) return 0;
  if (c.chan>=5) {
    c.chan-=5;
    return pcm.dispatch(c);
  }
  Channel& ch=chan[c.chan];
  switch (c.cmd) {
    case DIV_CMD_NOTE_ON:
      if (c.value!=DIV_NOTE_NULL) {
        ch.baseFreq=ch.calcBaseFreq(c.value);
        ch.freqChanged=true;
        ch.note=c.value;
      }
      ch.active=true;
      ch.keyOn=true;
      ch.macroInit(parent->getIns(ch.ins,DIV_INS_STD));
      if (!ch.std.vol.will) ch.outVol=ch.vol;
      break;
    case DIV_CMD_NOTE_OFF:
      ch.active=false;
      ch.keyOff=true;
      ch.macroInit(NULL);
      break;
    case DIV_CMD_NOTE_OFF_ENV:
    case DIV_CMD_ENV_RELEASE:
      ch.std.release();
      break;
    case DIV_CMD_INSTRUMENT:
      ch.ins=c.value;
      break;
    case DIV_CMD_VOLUME:
      ch.vol=c.value;
      if (!ch.std.vol.has) ch.outVol=c.value;
      writeReg(c.chan<3?6+c.chan:0x0a+c.chan-3,(unsigned char)(isMuted[c.chan]?0:ch.outVol));
      break;
    case DIV_CMD_GET_VOLUME:
      return ch.vol;
    case DIV_CMD_PITCH:
      ch.pitch=c.value;
      ch.freqChanged=true;
      break;
    case DIV_CMD_LEGATO:
      ch.baseFreq=ch.calcBaseFreq(c.value);
      ch.freqChanged=true;
      ch.note=c.value;
      break;
    case DIV_CMD_NOTE_PORTA: {
      int target=ch.calcBaseFreq(c.value2);
      bool done=false;
      if (target>ch.baseFreq) {
        ch.baseFreq+=c.value;
        if (ch.baseFreq>=target) { ch.baseFreq=target; done=true; }
      } else {
        ch.baseFreq-=c.value;
        if (ch.baseFreq<=target) { ch.baseFreq=target; done=true; }
      }
      ch.freqChanged=true;
      if (done) { ch.inPorta=false; return 2; }
      break;
    }
    case DIV_CMD_PRE_PORTA:
      ch.inPorta=c.value;
      break;
    case DIV_CMD_STD_NOISE_MODE:
      writeReg(0x09,(unsigned char)c.value);
      break;
    case DIV_CMD_GET_VOLMAX:
      return 15;
    case DIV_CMD_MACRO_OFF:
      ch.std.mask(c.value,true);
      break;
    case DIV_CMD_MACRO_ON:
      ch.std.mask(c.value,false);
      break;
    case DIV_CMD_MACRO_RESTART:
      ch.std.restart(c.value);
      break;
    default:
      break;
  }
  return 1;
}

SharedChannel* DivPlatformSMoreMasterSystemII::getChanState(int ch) {
  if (ch<0 || ch>=7) return NULL;
  return ch<5?&chan[ch]:pcm.getChanState(ch-5);
}

DivMacroInt* DivPlatformSMoreMasterSystemII::getChanMacroInt(int ch) {
  if (ch<0 || ch>=7) return NULL;
  return ch<5?&chan[ch].std:pcm.getChanMacroInt(ch-5);
}

DivDispatchOscBuffer* DivPlatformSMoreMasterSystemII::getOscBuffer(int ch) {
  if (ch<0 || ch>=7) return NULL;
  return ch<5?oscBuf[ch]:pcm.getOscBuffer(ch-5);
}

unsigned char* DivPlatformSMoreMasterSystemII::getRegisterPool() {
  return regPool;
}

int DivPlatformSMoreMasterSystemII::getRegisterPoolSize() {
  return sizeof(regPool);
}

DivSamplePos DivPlatformSMoreMasterSystemII::getSamplePos(int ch) {
  if (ch<5 || ch>=7) return DivSamplePos();
  return pcm.getSamplePos(ch-5);
}

unsigned short DivPlatformSMoreMasterSystemII::getPan(int ch) {
  if (ch<5 || ch>=7) return 0;
  return pcm.getPan(ch-5);
}

void DivPlatformSMoreMasterSystemII::reset() {
  memset(regPool,0,sizeof(regPool));
  memset(phase,0,sizeof(phase));
  noisePhase=0.0;
  noiseLfsr=0x7fff;
  for (int i=0;i<5;i++) {
    chan[i]=Channel(parent->song.compatFlags.linearPitch);
    chan[i].pitchTable=&pitchTable;
    chan[i].std.setEngine(parent);
    isMuted[i]=false;
  }
  writeReg(0x12,1);
  pcm.reset();
}

void DivPlatformSMoreMasterSystemII::forceIns() {
  for (int i=0;i<5;i++) {
    chan[i].insChanged=true;
    chan[i].freqChanged=true;
  }
  pcm.forceIns();
}

void DivPlatformSMoreMasterSystemII::muteChannel(int ch, bool mute) {
  if (ch<0 || ch>=7) return;
  if (ch<5) {
    isMuted[ch]=mute;
    writeReg(ch<3?6+ch:0x0a+ch-3,(unsigned char)(mute?0:chan[ch].outVol));
  } else {
    pcm.muteChannel(ch-5,mute);
  }
}

int DivPlatformSMoreMasterSystemII::getOutputCount() {
  return 2;
}

bool DivPlatformSMoreMasterSystemII::getDCOffRequired() {
  return true;
}

void DivPlatformSMoreMasterSystemII::setFlags(const DivConfig& flags) {
  chipClock=flags.getInt("clockSel",0)==1?3550000:3580000;
  CHECK_CUSTOM_CLOCK;
  rate=chipClock/16;
  for (int i=0;i<5;i++) if (oscBuf[i]!=NULL) oscBuf[i]->setRate(rate);
  pitchTable.init(parent->song.tuning,chipClock,16,0x0fff,true,parent->song.compatFlags.linearPitch);
  pcm.setFlags(flags);
}

void DivPlatformSMoreMasterSystemII::notifyInsDeletion(void* ins) {
  for (int i=0;i<5;i++) chan[i].std.notifyInsDeletion((DivInstrument*)ins);
  pcm.notifyInsDeletion(ins);
}

void DivPlatformSMoreMasterSystemII::notifyInsChange(int ins) {
  pcm.notifyInsChange(ins);
}

void DivPlatformSMoreMasterSystemII::notifySampleChange(int sample) {
  pcm.notifySampleChange(sample);
}

void DivPlatformSMoreMasterSystemII::notifyPitchTable(int sample) {
  pitchTable.init(parent->song.tuning,chipClock,16,0x0fff,true,parent->song.compatFlags.linearPitch);
  pcm.notifyPitchTable(sample);
}

unsigned int DivPlatformSMoreMasterSystemII::getMaxFreq(int ch) {
  return ch<5?0x0fff:0xffffff;
}

void DivPlatformSMoreMasterSystemII::poke(unsigned int addr, unsigned short val) {
  writeReg(addr,(unsigned char)val);
}

void DivPlatformSMoreMasterSystemII::poke(std::vector<DivRegWrite>& wlist) {
  for (DivRegWrite& w:wlist) writeReg(w.addr,(unsigned char)w.val);
}

int DivPlatformSMoreMasterSystemII::init(DivEngine* p, int channels, int sugRate, const DivConfig& flags) {
  parent=p;
  dumpWrites=false;
  skipRegisterWrites=false;
  for (int i=0;i<5;i++) oscBuf[i]=new DivDispatchOscBuffer;
  setFlags(flags);
  pcm.init(parent,2,sugRate,flags);
  reset();
  return 7;
}

void DivPlatformSMoreMasterSystemII::quit() {
  for (int i=0;i<5;i++) delete oscBuf[i];
  pcm.quit();
}

DivPlatformSMoreMasterSystemII::~DivPlatformSMoreMasterSystemII() {
}
