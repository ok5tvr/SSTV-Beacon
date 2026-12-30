#pragma once
#include <cstdint>
#include <cstddef>

namespace beacon::camera {
constexpr int W=320,H=240;
struct Settings {
  int32_t version=1, format=0, xclk=20, quality=12;
  int32_t brightness=0, contrast=0, saturation=0, wb=0;
  int32_t aec=1, aeLevel=0, exposure=300, agc=1, gain=8;
  int32_t mirror=0, flip=0, rotation=0, af=0, swapRB=0;
};
inline bool within(int32_t v,int32_t min,int32_t max){return v>=min&&v<=max;}
inline bool valid(const Settings& s){
  return s.version==1&&within(s.format,0,1)&&(s.xclk==10||s.xclk==20)&&within(s.quality,10,40)&&
    within(s.brightness,-2,2)&&within(s.contrast,-2,2)&&within(s.saturation,-2,2)&&within(s.wb,0,4)&&
    within(s.aec,0,1)&&within(s.aeLevel,-2,2)&&within(s.exposure,0,1200)&&within(s.agc,0,1)&&within(s.gain,0,30)&&
    within(s.mirror,0,1)&&within(s.flip,0,1)&&(s.rotation==0||s.rotation==90||s.rotation==180||s.rotation==270)&&
    within(s.af,0,1)&&within(s.swapRB,0,1);
}
inline uint16_t rgb565(uint8_t r,uint8_t g,uint8_t b){
  return uint16_t((r&0xf8)<<8)|uint16_t((g&0xfc)<<3)|(b>>3);
}
inline uint16_t swapRB565(uint16_t p){return (p&0x07e0)|((p&0xf800)>>11)|((p&0x001f)<<11);}
// Rotate clockwise. For portrait rotations fit 180x240 centrally without distortion.
inline int sourceIndex(int x,int y,int rotation){
  if(x<0||x>=W||y<0||y>=H)return -1;
  if(rotation==180)return (H-1-y)*W+W-1-x;
  if(rotation==90||rotation==270){
    if(x<70||x>=250)return -1;
    int u=(x-70)*4/3,v=y*4/3;
    return rotation==90?(H-1-u)*W+v:u*W+(W-1-v);
  }
  return y*W+x;
}
// Validate the baseline JPEG header before calling the older unbounded decoder.
// Accept only 8-bit, three-component QVGA produced by our own camera.
inline bool jpegQvga(const uint8_t* p,size_t n){
  if(!p||n<4||p[0]!=0xff||p[1]!=0xd8)return false;
  size_t i=2;
  while(i<n){
    if(p[i++]!=0xff)return false;
    while(i<n&&p[i]==0xff)++i;
    if(i>=n)return false;
    uint8_t m=p[i++];
    if(m==0xda||m==0xd9||i+2>n)return false;
    size_t len=(size_t(p[i])<<8)|p[i+1];
    if(len<2||len>n-i)return false;
    if(m==0xc0)return len==17&&p[i+2]==8&&((int(p[i+3])<<8)|p[i+4])==H&&
      ((int(p[i+5])<<8)|p[i+6])==W&&p[i+7]==3;
    if(m>=0xc1&&m<=0xcf&&m!=0xc4&&m!=0xc8&&m!=0xcc)return false;
    i+=len;
  }
  return false;
}
}
