#ifndef _SMORE_MASTER_SYSTEM_II_H
#define _SMORE_MASTER_SYSTEM_II_H

#include "../dispatch.h"
#include "pcmdac.h"

class DivPlatformSMoreMasterSystemII: public DivDispatch {
  struct Channel: public SharedChannel {
    Channel(bool linear=true): SharedChannel(15,linear) {}
  };
  Channel chan[5];
  DivDispatchOscBuffer* oscBuf[5];
  bool isMuted[5];
  double phase[3];
  double noisePhase;
  unsigned int noiseLfsr;
  unsigned char regPool[0x13];
  DivPitchTable pitchTable;
  DivPlatformPCMDAC pcm;
  void writeReg(unsigned int addr, unsigned char val);
  public:
    void acquire(short** buf, size_t len);
    int dispatch(DivCommand c);
    SharedChannel* getChanState(int ch);
    DivMacroInt* getChanMacroInt(int ch);
    DivDispatchOscBuffer* getOscBuffer(int ch);
    unsigned char* getRegisterPool();
    int getRegisterPoolSize();
    DivSamplePos getSamplePos(int ch);
    unsigned short getPan(int ch);
    void reset();
    void forceIns();
    void tick(bool sysTick=true);
    void muteChannel(int ch, bool mute);
    int getOutputCount();
    bool getDCOffRequired();
    void setFlags(const DivConfig& flags);
    void notifyInsDeletion(void* ins);
    void notifyInsChange(int ins);
    void notifySampleChange(int sample);
    void notifyPitchTable(int sample=-1);
    unsigned int getMaxFreq(int ch);
    void poke(unsigned int addr, unsigned short val);
    void poke(std::vector<DivRegWrite>& wlist);
    const char** getRegisterSheet();
    int init(DivEngine* parent, int channels, int sugRate, const DivConfig& flags);
    void quit();
    ~DivPlatformSMoreMasterSystemII();
};

#endif
