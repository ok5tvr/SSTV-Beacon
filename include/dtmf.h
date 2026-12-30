#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

namespace beacon {
constexpr int SAMPLE_RATE=6250, BLOCK=250;
constexpr float FREQ[8]={697,770,852,941,1209,1336,1477,1633};
constexpr char KEYS[4][4]={{'1','2','3','A'},{'4','5','6','B'},{'7','8','9','C'},{'*','0','#','D'}};

struct Detector {
  float coef[8]{}, window[BLOCK]{};
  int16_t samples[BLOCK]{};
  unsigned n=0, stable=0, silence=0;
  char candidate=0, held=0;
  float lowHz=0, highHz=0, rms=0, confidence=0;
  Detector(){
    for(int k=0;k<8;k++) coef[k]=2*cosf(6.28318530718f*FREQ[k]/SAMPLE_RATE);
    for(int i=0;i<BLOCK;i++) window[i]=0.5f-0.5f*cosf(6.28318530718f*i/(BLOCK-1));
  }
  void reset(){ n=stable=silence=0; candidate=held=0; lowHz=highHz=rms=confidence=0; }
  char analyze(){
    float mean=0, energy=0, p[8]{};
    for(auto v:samples) mean+=v;
    mean/=BLOCK;
    for(int i=0;i<BLOCK;i++){float x=(samples[i]-mean)*window[i];energy+=x*x;}
    rms=sqrtf(energy/BLOCK);
    if(rms<1.6f){lowHz=highHz=confidence=0;return 0;}
    for(int k=0;k<8;k++){
      float a=0,b=0;
      for(int i=0;i<BLOCK;i++){float v=(samples[i]-mean)*window[i]+coef[k]*a-b;b=a;a=v;}
      p[k]=a*a+b*b-coef[k]*a*b;
    }
    int lo=0,hi=4; for(int i=1;i<4;i++)if(p[i]>p[lo])lo=i;
    for(int i=5;i<8;i++)if(p[i]>p[hi])hi=i;
    float l2=0,h2=0;for(int i=0;i<4;i++)if(i!=lo&&p[i]>l2)l2=p[i];
    for(int i=4;i<8;i++)if(i!=hi&&p[i]>h2)h2=p[i];
    lowHz=FREQ[lo];highHz=FREQ[hi];
    confidence=(p[lo]+p[hi])/(energy*BLOCK/2);
    // Hann window max ~0.66; require both groups and reject speech/single tones.
    if(confidence<0.42f || p[lo]<5*l2 || p[hi]<5*h2 ||
       p[lo]<0.16f*p[hi] || p[hi]<0.16f*p[lo] ||
       p[lo]<0.065f*energy*BLOCK || p[hi]<0.065f*energy*BLOCK) return 0;
    return KEYS[lo][hi-4];
  }
  char push(int16_t v){
    samples[n++]=v;if(n<BLOCK)return 0;n=0;
    char c=analyze();
    if(!c){candidate=0;stable=0;if(++silence>=1)held=0;return 0;}
    silence=0;
    if(c!=candidate){candidate=c;stable=1;}else if(stable<3)++stable;
    if(stable>=2&&c!=held){held=c;return c;}return 0;
  }
};

struct Command {
  char buf[17]{}; unsigned n=0; uint32_t last=0;
  void reset(){n=0;buf[0]=0;last=0;}
  bool push(char c,uint32_t now,const char* expected){
    if(n && uint32_t(now-last)>2000)reset();
    if(c=='*'){reset();buf[n++]='*';buf[n]=0;last=now;return false;}
    if(!n)return false;
    if(n>=sizeof(buf)-1){reset();return false;}
    buf[n++]=c;buf[n]=0;last=now;
    if(c=='#'){bool ok=strcmp(buf,expected)==0;reset();return ok;}
    if(strncmp(buf,expected,n)!=0)reset();
    return false;
  }
};
}
