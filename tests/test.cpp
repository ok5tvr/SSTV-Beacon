#include "dtmf.h"
#include "robot36.h"
#include "camera_settings.h"
#include <cassert>
#include <cstdio>
#include <vector>
#include <string>
#include <random>
using namespace beacon;
int main(){
  Detector d; std::mt19937 rnd(42);std::normal_distribution<float> noise(0,2);
  std::string got; uint32_t t=0; Command cmd; int accepted=0;
  auto sample=[&](float v){if(char c=d.push(int16_t(v))){got+=c;if(cmd.push(c,t*1000/SAMPLE_RATE,"*36#"))accepted++;}++t;};
  for(char key:std::string("*36#")){
    int a=0,b=0;for(int i=0;i<4;i++)for(int j=0;j<4;j++)if(KEYS[i][j]==key){a=i;b=j;}
    for(int i=0;i<1000;i++)sample(20+24*sin(6.2831853*FREQ[a]*i/SAMPLE_RATE)+20*sin(6.2831853*FREQ[b+4]*i/SAMPLE_RATE)+noise(rnd));
    for(int i=0;i<500;i++)sample(noise(rnd));
  }
  assert(got=="*36#" && accepted==1);
  // reject single-tone carrier modulation and wrong command
  for(int i=0;i<2500;i++)sample(35*sin(6.2831853*770*i/SAMPLE_RATE)+noise(rnd));
  assert(got=="*36#");
  std::string all;
  for(int a=0;a<4;a++)for(int b=0;b<4;b++){
    for(int i=0;i<1000;i++){auto c=d.push(int16_t(16+24*sin(6.2831853*FREQ[a]*i/SAMPLE_RATE)+20*sin(6.2831853*FREQ[b+4]*i/SAMPLE_RATE)+noise(rnd)));if(c)all+=c;}
    for(int i=0;i<500;i++)d.push(0);
  }
  assert(all=="123A456B789C*0#D");
  assert(!cmd.push('*',10000,"*36#"));assert(!cmd.push('3',10020,"*36#"));assert(!cmd.push('6',13000,"*36#"));assert(!cmd.push('#',13030,"*36#"));
  std::vector<uint16_t> image(320*240,0xffff);
  assert(tx::tone(image.data(),0)==1900&&tx::tone(image.data(),300000)==1200&&tx::tone(image.data(),tx::HEADER)==1200);
  assert(tx::tone(image.data(),tx::HEADER+12000)==2300&&tx::tone(image.data(),tx::END)==0);
  for(unsigned u=0;u<tx::END;u+=25){unsigned f=tx::tone(image.data(),u);assert(f>=1100&&f<=2300);}
  puts("DTMF 16 keys, command, timeout, single-tone reject and Robot36 timing: PASS");
  camera::Settings s;assert(camera::valid(s));s.format=1;s.rotation=270;s.xclk=10;assert(camera::valid(s));
  s.rotation=45;assert(!camera::valid(s));s.rotation=90;s.brightness=3;assert(!camera::valid(s));
  assert(camera::rgb565(255,0,0)==0xf800&&camera::rgb565(0,255,0)==0x07e0&&camera::rgb565(0,0,255)==0x001f);
  assert(camera::swapRB565(0xf800)==0x001f&&camera::swapRB565(0x07e0)==0x07e0);
  assert(camera::sourceIndex(0,0,0)==0&&camera::sourceIndex(0,0,180)==76799);
  assert(camera::sourceIndex(70,0,90)==239*320&&camera::sourceIndex(70,0,270)==319);
  for(int y=0;y<240;y++)for(int x=0;x<320;x++)for(int rotation:{0,90,180,270}){
    int i=camera::sourceIndex(x,y,rotation);
    if((rotation==90||rotation==270)&&(x<70||x>=250))assert(i==-1);
    else assert(i>=0&&i<76800);
  }
  uint8_t jpeg[]={0xff,0xd8,0xff,0xe0,0,4,0,0,0xff,0xc0,0,17,8,0,240,1,64,3,1,0x22,0,2,0x11,1,3,0x11,1,0xff,0xd9};
  assert(camera::jpegQvga(jpeg,sizeof(jpeg)));
  for(size_t len=0;len<27;len++)assert(!camera::jpegQvga(jpeg,len));
  jpeg[16]=65;assert(!camera::jpegQvga(jpeg,sizeof(jpeg)));jpeg[16]=64;
  jpeg[9]=0xc2;assert(!camera::jpegQvga(jpeg,sizeof(jpeg)));
  puts("Camera configuration, RGB565, orientation, and JPEG header validation: PASS");
}
