#pragma once
#include <cstdint>
// Timing and RGB565 -> Robot36 concept used in OK5TVR/esp32-lora-aprs-terminal.
namespace beacon::tx {
constexpr uint32_t HEADER=910000, END=HEADER+240*150000;
inline int channel(uint16_t p,int c){
  int r=(p>>11)*255/31,g=((p>>5)&63)*255/63,b=(p&31)*255/31;
  int v=c==0?(77*r+150*g+29*b+128)/256:c==1?128+(128*r-107*g-21*b)/256:128+(128*b-43*r-85*g)/256;
  return v<0?0:v>255?255:v;
}
inline unsigned tone(const uint16_t* p,uint32_t us){
  if(us<610000)return us>=300000&&us<310000?1200:1900;
  if(us<HEADER){unsigned i=(us-610000)/30000;return i==0||i==9?1200:i==4||i==8?1100:1300;}
  if(us>=END)return 0;
  unsigned row=(us-HEADER)/150000,t=(us-HEADER)%150000;
  if(t<9000)return 1200;
  if(t<12000)return 1500;
  if(t<100000)return 1500+channel(p[row*320+(t-12000)/275],0)*800/255;
  if(t<104500)return row&1?2300:1500;
  if(t<106000)return 1900;
  const uint16_t* a=p+(row&~1u)*320+2*((t-106000)/275);
  int c=1+(row&1),sum=channel(a[0],c)+channel(a[1],c)+channel(a[320],c)+channel(a[321],c);
  return 1500+sum*200/255;
}
}
