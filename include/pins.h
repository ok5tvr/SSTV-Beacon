#pragma once
namespace pins {
constexpr int CAM_XCLK=15, CAM_PCLK=13, CAM_VSYNC=6, CAM_HREF=7;
constexpr int CAM_SDA=4, CAM_SCL=5;
constexpr int CAM_D0=11, CAM_D1=9, CAM_D2=8, CAM_D3=10;
constexpr int CAM_D4=12, CAM_D5=18, CAM_D6=17, CAM_D7=16;
constexpr int RF_SCK=42, RF_MOSI=41, RF_MISO=14, RF_NSS=47;
constexpr int RF_RST=48, RF_DIO2=21;
constexpr int OLED_SDA=1, OLED_SCL=2;
constexpr int TEMP=40; // former SD DATA0: never insert a microSD card!
constexpr int BUTTON=0;
}
