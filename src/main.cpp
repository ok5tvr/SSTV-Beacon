#include <Arduino.h>
#include <SPI.h>
#include <RadioLib.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <esp_camera.h>
#include <img_converters.h>
#include <ESP32_OV5640_AF.h>
#include "camera_settings.h"
#include <esp_timer.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <atomic>
#include <time.h>
#include "pins.h"
#include "dtmf.h"
#include "robot36.h"
#include "web.h"

static constexpr size_t PIXELS=320*240, BMP_LEN=54+PIXELS*3, RING=8192;
static constexpr uint32_t QUIET_MS=2000;
static constexpr bool CAN_TX=ENABLE_RF_TX!=0;
static const char* CODE="*36#";
Module mod(pins::RF_NSS,RADIOLIB_NC,pins::RF_RST,RADIOLIB_NC,SPI,SPISettings(2000000,MSBFIRST,SPI_MODE0));
SX1278 radio(&mod);
Preferences prefs;
WebServer server(80);
OneWire oneWire(pins::TEMP); DallasTemperature thermometer(&oneWire);
Adafruit_SSD1306 oled(128,64,&Wire,-1);
bool oledOK=false, cameraOK=false, imageOK=false, armed=false, frequencyConfigured=false;
uint16_t* pixels=nullptr; uint8_t* bmp=nullptr;
uint8_t* jpegBgr=nullptr;
beacon::camera::Settings cameraCfg;
bool cameraInitialized=false, afReady=false;
uint16_t cameraPid=0;
String cameraDiag="Not initialized", afState="Disabled";
int afRaw=-1;
uint32_t cameraFrames=0,cameraErrors=0,cameraBytes=0,cameraMs=0;
OV5640 autofocus;
using CamSettings=beacon::camera::Settings;
struct CamField {const char* name; int32_t CamSettings::*field;};
constexpr CamField cameraFields[]={
  {"format",&CamSettings::format},{"xclk",&CamSettings::xclk},{"quality",&CamSettings::quality},
  {"brightness",&CamSettings::brightness},{"contrast",&CamSettings::contrast},{"saturation",&CamSettings::saturation},
  {"wb",&CamSettings::wb},{"aec",&CamSettings::aec},{"aeLevel",&CamSettings::aeLevel},{"exposure",&CamSettings::exposure},
  {"agc",&CamSettings::agc},{"gain",&CamSettings::gain},{"mirror",&CamSettings::mirror},{"flip",&CamSettings::flip},
  {"rotation",&CamSettings::rotation},{"af",&CamSettings::af},{"swapRB",&CamSettings::swapRB}
};
uint32_t rev=0, freq=434500, cooldown=180, lastBusy=0, lastTx=0, requests=0, queuedAt=0;
int threshold=-95; float temperature=NAN;
String pass, csrf, message="Inicializace", lastKey="-";
String apName, lastOledFrame;
bool apOK=false, oledCredentials=false;
uint32_t oledCredentialsAt=0;
constexpr uint32_t OLED_CREDENTIALS_MS=30000, BUTTON_HOLD_MS=1500;
enum class Mode:uint8_t{Idle,Rx,Tx,Fault};
enum class Job:uint8_t{None,Capture,Send,Test};
std::atomic<Mode> mode{Mode::Idle};
Job job=Job::None; bool prepared=false, didTx=false;
SemaphoreHandle_t gate=nullptr;
esp_timer_handle_t timer=nullptr;
std::atomic<uint32_t> head{0},tail{0},drops{0};
std::atomic<int> rssi2{-254};
struct Sample {int16_t v; uint32_t tick;};
Sample ring[RING]; uint32_t rxTick=0, priorTick=0, priorDrops=0;
uint64_t txStart=0, txPrev=0;uint32_t phase=0;
std::atomic<bool> txDone{false};
beacon::Detector detector; beacon::Command command;

class Canvas:public Adafruit_GFX{public:Canvas():Adafruit_GFX(320,240){} void drawPixel(int16_t x,int16_t y,uint16_t c)override{if(pixels&&x>=0&&x<320&&y>=0&&y<240)pixels[y*320+x]=c;}} canvas;
void note(const String& s){message=s;Serial.println(s);}
uint8_t readReg(uint8_t r){SPI.beginTransaction(SPISettings(2000000,MSBFIRST,SPI_MODE0)); digitalWrite(pins::RF_NSS,LOW);SPI.transfer(r&127);uint8_t v=SPI.transfer(0);digitalWrite(pins::RF_NSS,HIGH);SPI.endTransaction();return v;}
void writeReg(uint8_t r,uint8_t v){SPI.beginTransaction(SPISettings(2000000,MSBFIRST,SPI_MODE0));digitalWrite(pins::RF_NSS,LOW);SPI.transfer(r|128);SPI.transfer(v);digitalWrite(pins::RF_NSS,HIGH);SPI.endTransaction();}
int16_t readFei(){SPI.beginTransaction(SPISettings(2000000,MSBFIRST,SPI_MODE0));digitalWrite(pins::RF_NSS,LOW);SPI.transfer(0x1D);uint16_t v=uint16_t(SPI.transfer(0))<<8;v|=SPI.transfer(0);digitalWrite(pins::RF_NSS,HIGH);SPI.endTransaction();return int16_t(v);}
void tick(void*){
  if(xSemaphoreTake(gate,0)!=pdTRUE)return;
  Mode m=mode.load(std::memory_order_relaxed);uint64_t now=esp_timer_get_time();
  if(m==Mode::Rx){
    int16_t v=readFei();uint32_t t=uint32_t(now);
    uint32_t h=head.load(std::memory_order_relaxed);
    if(h-tail.load(std::memory_order_acquire)<RING){ring[h&(RING-1)]={v,t};head.store(h+1,std::memory_order_release);}else drops++;
    if(++rxTick>=125){rxTick=0;rssi2.store(-int(readReg(0x11)));}
  }else if(m==Mode::Tx&&!txDone.load()){
    uint32_t elapsed=uint32_t(now-txStart);
    unsigned f=beacon::tx::tone(pixels,elapsed);
    if(!f){digitalWrite(pins::RF_DIO2,LOW);writeReg(0x01,(readReg(0x01)&0xf8)|1);txDone.store(true);}
    else {phase=(phase+uint64_t(f)*(now-txPrev))%1000000;txPrev=now;digitalWrite(pins::RF_DIO2,phase>=500000);}
  }
  xSemaphoreGive(gate);
}
void stopRadio(){
  if(timer)esp_timer_stop(timer);
  xSemaphoreTake(gate,portMAX_DELAY);mode.store(Mode::Idle);
  pinMode(pins::RF_DIO2,INPUT);radio.standby();xSemaphoreGive(gate);
}
bool check(int16_t result,const char* where){if(result==RADIOLIB_ERR_NONE)return true;note(String(where)+": "+result);return false;}
bool startRx(){
  if(!gate||!timer)return false;
  stopRadio();
  if(!check(radio.beginFSK(freq/1000.0f,4.8,2.4,12.5,2,16,false),"beginFSK RX")||
     !check(radio.setBitRate(25.0),"setBitRate")||
     !check(radio.disableBitSync(),"disableBitSync")||
     !check(radio.receiveDirect(),"receiveDirect")){mode.store(Mode::Fault);return false;}
  // RegRxConfig: disable automatic AFC (bit 4); FEI remains the signed discriminator.
  writeReg(0x0D,readReg(0x0D)&~0x10);
  head.store(0);tail.store(0);rxTick=0;priorTick=0;priorDrops=drops.load();rssi2.store(-254);
  detector.reset();command.reset();lastBusy=millis();mode.store(Mode::Rx);
  if(esp_timer_start_periodic(timer,160)!=ESP_OK){stopRadio();mode.store(Mode::Fault);note("RX timer failed");return false;}
  return true;
}
bool startTx(){
  if(!CAN_TX||!armed||!imageOK)return false;
  stopRadio();
  if(!check(radio.beginFSK(freq/1000.0f,4.8,2.5,12.5,2,16,false),"beginFSK TX")||
     !check(radio.setDataShaping(RADIOLIB_SHAPING_NONE),"shaping")||
     !check(radio.disableBitSync(),"TX bit sync")){startRx();return false;}
  // Direct FSK alternates the RF frequency at the audio tone rate. No LoRa packets.
  pinMode(pins::RF_DIO2,OUTPUT);digitalWrite(pins::RF_DIO2,LOW);
  if(!check(radio.transmitDirect(),"transmitDirect")){startRx();return false;}
  txDone.store(false);phase=0;txStart=txPrev=esp_timer_get_time();mode.store(Mode::Tx);
  if(esp_timer_start_periodic(timer,25)!=ESP_OK){stopRadio();startRx();note("TX timer failed");return false;}
  note("Robot 36 TX");return true;
}
bool initCamera(){
  cameraOK=false; cameraPid=0; afReady=false; afRaw=-1; afState="Disabled";
  if(cameraInitialized){
    esp_err_t de=esp_camera_deinit();
    if(de!=ESP_OK){cameraDiag=String("Camera deinit error ")+de;note(cameraDiag);return false;}
    cameraInitialized=false;
  }
  if(!pixels||!bmp){cameraDiag="No PSRAM image buffers";note(cameraDiag);return false;}
  if(cameraCfg.format&&!jpegBgr)jpegBgr=(uint8_t*)heap_caps_malloc(PIXELS*3,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(cameraCfg.format&&!jpegBgr){cameraDiag="No JPEG decode buffer";note(cameraDiag);return false;}
  camera_config_t c={};
  c.ledc_channel=LEDC_CHANNEL_0;c.ledc_timer=LEDC_TIMER_0;
  c.pin_d0=pins::CAM_D0;c.pin_d1=pins::CAM_D1;c.pin_d2=pins::CAM_D2;c.pin_d3=pins::CAM_D3;
  c.pin_d4=pins::CAM_D4;c.pin_d5=pins::CAM_D5;c.pin_d6=pins::CAM_D6;c.pin_d7=pins::CAM_D7;
  c.pin_xclk=pins::CAM_XCLK;c.pin_pclk=pins::CAM_PCLK;c.pin_vsync=pins::CAM_VSYNC;c.pin_href=pins::CAM_HREF;
  c.pin_sccb_sda=pins::CAM_SDA;c.pin_sccb_scl=pins::CAM_SCL;c.pin_pwdn=-1;c.pin_reset=-1;
  c.xclk_freq_hz=cameraCfg.xclk*1000000;c.pixel_format=cameraCfg.format?PIXFORMAT_JPEG:PIXFORMAT_RGB565;c.frame_size=FRAMESIZE_QVGA;c.jpeg_quality=cameraCfg.quality;c.fb_count=1;c.fb_location=CAMERA_FB_IN_PSRAM;c.grab_mode=CAMERA_GRAB_WHEN_EMPTY;
  esp_err_t e=esp_camera_init(&c);
  if(e!=ESP_OK){cameraDiag=String("Camera init error ")+e;note(cameraDiag);return false;}
  cameraInitialized=true;
  sensor_t* s=esp_camera_sensor_get();
  if(!s){cameraDiag="Camera sensor missing";note(cameraDiag);return false;}
  cameraPid=s->id.PID;Serial.printf("Camera PID: 0x%04x\n",cameraPid);
  bool ok=true;
  auto apply=[&](int result,const char* name){if(result!=0){ok=false;cameraDiag=String("Camera control failed: ")+name;Serial.println(cameraDiag);}};
  apply(s->set_brightness(s,cameraCfg.brightness),"brightness");
  apply(s->set_contrast(s,cameraCfg.contrast),"contrast");
  apply(s->set_saturation(s,cameraCfg.saturation),"saturation");
  apply(s->set_whitebal(s,1),"whitebal");
  apply(s->set_awb_gain(s,1),"awb gain");
  apply(s->set_wb_mode(s,cameraCfg.wb),"white balance preset");
  apply(s->set_exposure_ctrl(s,cameraCfg.aec),"AEC");
  if(cameraCfg.aec)apply(s->set_ae_level(s,cameraCfg.aeLevel),"AE level");
  else apply(s->set_aec_value(s,cameraCfg.exposure),"manual exposure");
  apply(s->set_gain_ctrl(s,cameraCfg.agc),"AGC");
  if(!cameraCfg.agc)apply(s->set_agc_gain(s,cameraCfg.gain),"manual gain");
  apply(s->set_hmirror(s,cameraCfg.mirror),"mirror");
  apply(s->set_vflip(s,cameraCfg.flip),"flip");
  if(!ok){note(cameraDiag);return false;}
  cameraDiag="Ready";
  // AF firmware is opt-in. A matching sensor PID does not prove a powered lens actuator.
  if(cameraCfg.af){
    if(cameraPid!=0x5640||!autofocus.start(s))afState="Unsupported sensor";
    else {
      int rc=autofocus.focusInit();
      if(rc==0)rc=autofocus.autoFocusMode();
      if(rc==0){afReady=true;afRaw=autofocus.getFWStatus();afState="AF firmware running; lens unverified";}
      else {afState=String("AF init/command failed: ")+rc;Serial.println(afState);}
    }
  }
  return true;
}
bool cameraFailure(const String& detail,uint32_t started){
  cameraErrors++;cameraMs=millis()-started;cameraDiag=detail;note(detail);return false;
}
bool readCameraFrame(){
  uint32_t started=millis();
  if(!cameraOK)return cameraFailure("Camera unavailable",started);
  // Release a frame queued before the request, then acquire a fresh frame.
  camera_fb_t* stale=esp_camera_fb_get();if(stale)esp_camera_fb_return(stale);
  camera_fb_t* fb=esp_camera_fb_get();
  if(!fb)return cameraFailure("No camera frame",started);
  cameraBytes=fb->len;
  bool jpeg=cameraCfg.format==1;
  bool validFrame=fb->buf&&fb->width==320&&fb->height==240&&
    (jpeg?(fb->format==PIXFORMAT_JPEG&&jpegBgr&&beacon::camera::jpegQvga(fb->buf,fb->len)):
      (fb->format==PIXFORMAT_RGB565&&fb->len==PIXELS*2));
  if(!validFrame){esp_camera_fb_return(fb);return cameraFailure("Invalid camera frame (format/size)",started);}
  if(jpeg&&!fmt2rgb888(fb->buf,fb->len,PIXFORMAT_JPEG,jpegBgr)){
    esp_camera_fb_return(fb);return cameraFailure("JPEG decode failed",started);
  }
  // Old esp32-camera fmt2rgb888 emits BGR bytes. RGB565 from the camera is high-byte first.
  // Optional R/B swap allows correcting board-specific colour-order differences.
  for(int y=0;y<240;y++)for(int x=0;x<320;x++){
    int i=beacon::camera::sourceIndex(x,y,cameraCfg.rotation);
    uint16_t p=0;
    if(i>=0){
      if(jpeg){const uint8_t* b=jpegBgr+3*i;p=beacon::camera::rgb565(b[2],b[1],b[0]);}
      else p=(uint16_t(fb->buf[2*i])<<8)|fb->buf[2*i+1];
      if(cameraCfg.swapRB)p=beacon::camera::swapRB565(p);
    }
    pixels[y*320+x]=p;
  }
  esp_camera_fb_return(fb);
  if(afReady)afRaw=autofocus.getFWStatus();
  cameraFrames++;cameraMs=millis()-started;cameraDiag="Frame OK";
  return true;
}
void le(uint8_t* p,uint32_t v,int n){for(int i=0;i<n;i++)p[i]=v>>(8*i);}
void makeBmp(){memset(bmp,0,54);bmp[0]='B';bmp[1]='M';le(bmp+2,BMP_LEN,4);le(bmp+10,54,4);le(bmp+14,40,4);le(bmp+18,320,4);le(bmp+22,240,4);le(bmp+26,1,2);le(bmp+28,24,2);le(bmp+34,PIXELS*3,4);
  for(unsigned y=0;y<240;y++)for(unsigned x=0;x<320;x++){uint16_t p=pixels[(239-y)*320+x];uint8_t* d=bmp+54+(y*320+x)*3;d[0]=(p&31)*255/31;d[1]=((p>>5)&63)*255/63;d[2]=(p>>11)*255/31;}
}
String tempText(){return isnan(temperature)?"N/A":String(temperature,1)+" C";}
void overlay(){
  canvas.setTextWrap(false);canvas.setTextColor(0xffff);canvas.fillRect(0,0,320,23,0);
  canvas.setTextSize(2);canvas.setCursor(5,4);canvas.print("OK0BPL");canvas.setTextSize(1);canvas.setCursor(156,8);canvas.print("RADYNE / JN69RQ");
  canvas.fillRect(0,222,320,18,0);canvas.setCursor(5,227);canvas.print("TEMP ");canvas.print(tempText());
  time_t t=time(nullptr);struct tm tm{};char text[32]="UTC --:--";
  if(t>1700000000&&gmtime_r(&t,&tm))strftime(text,sizeof(text),"%d.%m.%Y %H:%M UTC",&tm);
  canvas.setCursor(137,227);canvas.print(text);
}
bool capture(bool test){
  if(!pixels||!bmp){note("PSRAM unavailable");return false;}
  thermometer.requestTemperatures();float v=thermometer.getTempCByIndex(0);temperature=(v>=-55&&v<=125&&v!=85)?v:NAN;
  if(test){const uint16_t colors[]={0xffff,0xffe0,0x07ff,0x07e0,0xf81f,0xf800,0x001f,0};for(unsigned y=0;y<240;y++)for(unsigned x=0;x<320;x++)pixels[y*320+x]=colors[x/40];canvas.setTextSize(2);canvas.setTextColor(0xffff,0);canvas.setCursor(75,108);canvas.print("ROBOT 36 TEST");}
  else if(!readCameraFrame())return false;
  overlay();makeBmp();imageOK=true;rev++;note("Snímek v PSRAM");return true;
}
bool cooling(){return didTx && uint32_t(millis()-lastTx)<cooldown*1000u;}
bool enqueue(Job j){
  if(job!=Job::None||(mode.load()!=Mode::Rx&&!(j==Job::Capture&&mode.load()==Mode::Fault)))return false;
  if(j!=Job::Capture&&(!CAN_TX||!armed||cooling()))return false;
  job=j;prepared=false;queuedAt=millis();note("Požadavek zařazen");return true;
}
void consume(){
  bool carrier=rssi2.load()>threshold*2;if(carrier)lastBusy=millis();
  uint32_t d=drops.load();if(d!=priorDrops){priorDrops=d;detector.reset();command.reset();priorTick=0;}
  uint32_t t=tail.load(), h=head.load(std::memory_order_acquire);
  if(h-t>2048){tail.store(h);detector.reset();command.reset();priorTick=0;return;}
  while(t!=h){Sample s=ring[t&(RING-1)];t++;tail.store(t,std::memory_order_release);
    if(!carrier){detector.reset();priorTick=0;continue;}
    if(priorTick&&(uint32_t(s.tick-priorTick)<80||uint32_t(s.tick-priorTick)>240)){detector.reset();command.reset();}
    priorTick=s.tick;char c=detector.push(s.v);if(!c)continue;
    lastKey=String(c);Serial.printf("DTMF %c RSSI %.1f rms %.1f confidence %.2f\n",c,rssi2.load()/2.0,detector.rms,detector.confidence);
    if(command.push(c,millis(),CODE)){requests++;if(CAN_TX&&armed){if(!enqueue(Job::Send))note("DTMF: busy/cooldown");}else{note("DTMF *36# valid (TX inhibited)");if(!CAN_TX)enqueue(Job::Capture);}}
  }
  if(!carrier&&uint32_t(millis()-lastBusy)>2000)command.reset();
}
void serviceJob(){
  if(mode.load()==Mode::Tx){
    if(txDone.load()||esp_timer_get_time()-txStart>39000000){bool ok=txDone.load();stopRadio();didTx=true;lastTx=millis();job=Job::None;prepared=false;if(startRx())note(ok?"Robot36 dokončen":"TX watchdog");}
    return;
  }
  if(job==Job::None)return;
  if(uint32_t(millis()-queuedAt)>30000||((job==Job::Send||job==Job::Test)&&!armed)){job=Job::None;prepared=false;note("Požadavek zrušen");return;}
  // Camera-only test is possible even before connecting a working Ra-02.
  if(job==Job::Capture&&mode.load()==Mode::Fault){capture(false);job=Job::None;return;}
  if(mode.load()!=Mode::Rx||uint32_t(millis()-lastBusy)<QUIET_MS)return;
  if(!prepared){stopRadio();bool ok=capture(job==Job::Test);bool rx=startRx();if(!ok||!rx||job==Job::Capture){job=Job::None;return;}prepared=true;return;}
  if(!startTx()){job=Job::None;prepared=false;note("TX failed or disabled");}
}
String stateName(){switch(mode.load()){case Mode::Rx:return job==Job::None?"RX FEI":"Čekám na volný kanál";case Mode::Tx:return "TX Robot 36";case Mode::Fault:return "Chyba rádia";default:return "Idle";}}
// Keep passwords on the physical display only, never add them to the status API.
// Default font: 21 columns x 8 rows at 128x64, ASCII only.
void showOledCredentials(){
  if(!oledOK)return;
  oledCredentials=true;
  oledCredentialsAt=millis();
}
void renderOled(){
  if(!oledOK)return;
  if(oledCredentials&&uint32_t(millis()-oledCredentialsAt)>=OLED_CREDENTIALS_MS)oledCredentials=false;
  String apIp=apOK?WiFi.softAPIP().toString():String("unavailable");
  String lanIp=WiFi.status()==WL_CONNECTED?WiFi.localIP().toString():String("--");
  String frame;
  if(oledCredentials){
    frame=String("OK0BPL WiFi\n")+apName+"\nAP "+apIp+"\nUSER admin\nPASS\n"+pass+"\nLAN "+lanIp+"\nHold BOOT: WiFi";
  }else{
    const char* state=mode.load()==Mode::Fault?"RADIO ERROR":mode.load()==Mode::Rx?(job==Job::None?"RX FEI":"RX WAIT"):"IDLE";
    frame=String("OK0BPL RADYNE\n")+state+"\n"+String(freq)+" kHz\nRSSI "+String(rssi2.load()/2.0,1)+" dBm\nDTMF "+lastKey+" T "+tempText()+"\nAP "+apIp+"\nLAN "+lanIp+"\nHold BOOT: WiFi";
  }
  if(frame==lastOledFrame)return;
  oled.clearDisplay();oled.setTextSize(1);oled.setTextColor(SSD1306_WHITE);
  oled.setTextWrap(false);oled.setCursor(0,0);oled.print(frame);
  oled.display();lastOledFrame=frame;
}
void serviceButton(){
  static bool raw=false,stable=false,held=false;
  static uint32_t changedAt=0,pressedAt=0;
  bool pressed=digitalRead(pins::BUTTON)==LOW;
  uint32_t now=millis();
  if(pressed!=raw){raw=pressed;changedAt=now;}
  if(raw!=stable&&uint32_t(now-changedAt)>=30){
    stable=raw;
    if(stable){pressedAt=now;held=false;}
    else if(!held){
      if(uint32_t(now-pressedAt)>=BUTTON_HOLD_MS)showOledCredentials();
      else enqueue(Job::Capture);
    }
  }
  if(stable&&raw&&!held&&uint32_t(now-pressedAt)>=BUTTON_HOLD_MS){
    held=true;showOledCredentials();
  }
}
String esc(String s){s.replace("\\","\\\\");s.replace("\"","\\\"");s.replace("\n"," ");s.replace("\r"," ");return s;}
bool auth(bool post=false){if(!server.authenticate("admin",pass.c_str())){server.requestAuthentication();return false;}if(post&&server.arg("csrf")!=csrf){server.send(403,"text/plain","Invalid token");return false;}return true;}
void reply(int c,const String& s){server.send(c,"text/plain; charset=utf-8",s);}
String cameraJson(){
  String s="{\"ready\":"+String(cameraOK?"true":"false")+",\"pid\":"+String(cameraPid)+",\"diag\":\""+esc(cameraDiag)+"\",\"afState\":\""+esc(afState)+"\",\"afRaw\":"+String(afRaw)+",\"frames\":"+String(cameraFrames)+",\"errors\":"+String(cameraErrors)+",\"bytes\":"+String(cameraBytes)+",\"ms\":"+String(cameraMs)+",\"psram\":"+String(ESP.getFreePsram())+",\"settings\":{";
  bool first=true;
  for(const auto& f:cameraFields){if(!first)s+=",";first=false;s+="\"";s+=f.name;s+="\":";s+=String(cameraCfg.*(f.field));}
  return s+"}}";
}
bool parseCameraSettings(CamSettings& cfg){
  cfg=CamSettings{};
  for(const auto& f:cameraFields){
    if(!server.hasArg(f.name))return false;
    String raw=server.arg(f.name);
    if(raw.length()==0||raw.length()>6)return false;
    char* end=nullptr;long v=strtol(raw.c_str(),&end,10);
    if(end==raw.c_str()||*end!='\0')return false;
    cfg.*(f.field)=int32_t(v);
  }
  return beacon::camera::valid(cfg);
}
void saveCameraSettings(){
  if(!auth(true))return;
  CamSettings requested;
  if(!parseCameraSettings(requested)){reply(400,"Neplatne nastaveni kamery");return;}
  bool wasRx=mode.load()==Mode::Rx;
  if(armed||job!=Job::None||mode.load()==Mode::Tx||(wasRx&&uint32_t(millis()-lastBusy)<QUIET_MS)){
    reply(409,"Zakaz TX a pockej na volny kanal");return;
  }
  if(wasRx)stopRadio();
  CamSettings old=cameraCfg;
  cameraCfg=requested;cameraOK=initCamera();
  bool saved=cameraOK&&prefs.putBytes("cameraV1",&cameraCfg,sizeof(cameraCfg))==sizeof(cameraCfg);
  if(!saved){
    String error=cameraOK?String("NVS save failed"):cameraDiag;
    cameraCfg=old;cameraOK=initCamera();
    cameraDiag=error+(cameraOK?"; previous settings restored":"; rollback failed");
    note(cameraDiag);
  }
  bool rxOK=!wasRx||startRx();
  if(!saved){reply(500,cameraDiag);return;}
  if(!rxOK){reply(500,"Kamera ulozena, ale RX selhal");return;}
  note("Camera settings saved");
  reply(200,cameraCfg.af&&!afReady?"Ulozeno; AF selhal, viz diagnostika":"Nastaveni kamery ulozeno");
}
void setupWeb(){
  server.on("/",HTTP_GET,[]{if(!auth())return;String p=FPSTR(WEB_PAGE);p.replace("__TOKEN__",csrf);server.send(200,"text/html; charset=utf-8",p);});
  server.on("/api/status",HTTP_GET,[]{if(!auth())return;String s="{\"state\":\""+stateName()+"\",\"message\":\""+esc(message)+"\",\"key\":\""+esc(lastKey)+"\",\"temp\":\""+tempText()+"\",\"rssi\":"+String(rssi2.load()/2.0,1)+",\"freq\":"+String(freq)+",\"threshold\":"+String(threshold)+",\"cooldown\":"+String(cooldown)+",\"drops\":"+String(drops.load())+",\"requests\":"+String(requests)+",\"rev\":"+String(rev)+",\"tx\":"+(CAN_TX?"true":"false")+",\"armed\":"+(armed?"true":"false")+",\"busy\":"+(job!=Job::None?"true":"false")+"}";server.send(200,"application/json",s);});
  server.on("/api/camera",HTTP_GET,[]{if(!auth())return;server.send(200,"application/json",cameraJson());});
  server.on("/api/camera",HTTP_POST,saveCameraSettings);
  server.on("/image.bmp",HTTP_GET,[]{if(!auth())return;if(!imageOK){reply(404,"No image");return;}server.sendHeader("Cache-Control","no-store");server.setContentLength(BMP_LEN);server.send(200,"image/bmp","");WiFiClient c=server.client();c.write(bmp,BMP_LEN);});
  server.on("/api/action",HTTP_POST,[]{if(!auth(true))return;String a=server.arg("action");if(a=="disarm"){armed=false;reply(200,"TX disabled");return;}if(a=="arm"){if(!CAN_TX){reply(403,"RX-only build");return;}if(!frequencyConfigured){reply(409,"Set and save an approved RF frequency first");return;}armed=true;reply(200,"TX enabled until reboot");return;}Job j=a=="capture"?Job::Capture:a=="send"?Job::Send:a=="test"?Job::Test:Job::None;if(j==Job::None){reply(400,"Unknown action");return;}bool ok=enqueue(j);reply(ok?202:409,ok?"Queued":"Busy, TX inhibited or cooldown");});
  server.on("/api/cfg",HTTP_POST,[]{if(!auth(true))return;if(job!=Job::None||armed){reply(409,"Disarm and wait first");return;}long f=server.arg("freq").toInt(),r=server.arg("rssi").toInt(),c=server.arg("cooldown").toInt();if(f<430000||f>440000||r< -125||r> -40||c<60||c>3600){reply(400,"Invalid configuration");return;}freq=f;threshold=r;cooldown=c;prefs.putUInt("freq",freq);frequencyConfigured=true;prefs.putInt("rssi",threshold);prefs.putUInt("cooldown",cooldown);bool ok=startRx();reply(ok?200:500,ok?"Saved":"RX failed");});
  server.on("/api/wifi",HTTP_POST,[]{if(!auth(true))return;String s=server.arg("ssid"),p=server.arg("password");if(s.length()>32||p.length()>63){reply(400,"Invalid WiFi");return;}prefs.putString("ssid",s);prefs.putString("wifi",p);reply(200,"Saved; restart manually");});
  server.begin();
}
String randomHex(){char s[17];snprintf(s,sizeof(s),"%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random());return s;}
void setup(){
  Serial.begin(115200);delay(200);pinMode(pins::BUTTON,INPUT_PULLUP);pinMode(pins::RF_NSS,OUTPUT);digitalWrite(pins::RF_NSS,HIGH);pinMode(pins::RF_DIO2,INPUT);
  prefs.begin("ok0bpl",false);pass=prefs.getString("admin","");if(pass.length()<8){pass=randomHex();prefs.putString("admin",pass);}csrf=randomHex();
  frequencyConfigured=prefs.isKey("freq");freq=prefs.getUInt("freq",434500);if(freq<430000||freq>440000){freq=434500;frequencyConfigured=false;}threshold=prefs.getInt("rssi",-95);if(threshold< -125||threshold> -40)threshold=-95;cooldown=prefs.getUInt("cooldown",180);if(cooldown<60||cooldown>3600)cooldown=180;
  apName="OK0BPL-"+String((uint32_t)ESP.getEfuseMac()&0xffff,HEX);
  WiFi.mode(WIFI_AP_STA);apOK=WiFi.softAP(apName.c_str(),pass.c_str());String ssid=prefs.getString("ssid","");if(ssid.length())WiFi.begin(ssid.c_str(),prefs.getString("wifi","").c_str());configTime(0,0,"pool.ntp.org","time.nist.gov");
  Serial.printf("AP: %s / admin password: %s / %s\n",apName.c_str(),pass.c_str(),WiFi.softAPIP().toString().c_str());
  thermometer.begin();thermometer.setResolution(11);pixels=(uint16_t*)heap_caps_malloc(PIXELS*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);bmp=(uint8_t*)heap_caps_malloc(BMP_LEN,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(prefs.getBytesLength("cameraV1")==sizeof(cameraCfg)){
    CamSettings stored;
    if(prefs.getBytes("cameraV1",&stored,sizeof(stored))==sizeof(stored)&&beacon::camera::valid(stored))cameraCfg=stored;
  }
  cameraOK=initCamera();
  // ESP32-camera uses I2C1 by default; optional OLED is on I2C0.
  if(Wire.begin(pins::OLED_SDA,pins::OLED_SCL,100000)){
    Wire.beginTransmission(0x3c);
    oledOK=Wire.endTransmission()==0&&oled.begin(SSD1306_SWITCHCAPVCC,0x3c,false,false);
  }
  // OLED is optional. Draw boot credentials before starting the FEI timer.
  if(oledOK){showOledCredentials();renderOled();}
  else Serial.println("Optional OLED not detected at 0x3C");
  SPI.begin(pins::RF_SCK,pins::RF_MISO,pins::RF_MOSI,pins::RF_NSS);
  gate=xSemaphoreCreateMutex();esp_timer_create_args_t args={};args.callback=&tick;args.dispatch_method=ESP_TIMER_TASK;args.name="rf";
  if(gate&&esp_timer_create(&args,&timer)==ESP_OK){if(startRx())note("RX FEI ready");}else{mode.store(Mode::Fault);note("Timer init failed");}
  setupWeb();
}
void loop(){
  // No HTTP writes during time-critical TX; web page resumes polling afterwards.
  if(mode.load()!=Mode::Tx){if(mode.load()==Mode::Rx)consume();server.handleClient();
    serviceButton();
    static uint32_t refresh=0;
    // Do not write to I2C while a carrier is present or during SSTV TX.
    if(oledOK&&rssi2.load()<=threshold*2&&uint32_t(millis()-refresh)>=1000){refresh=millis();renderOled();}
  }
  serviceJob();delay(1);
}
