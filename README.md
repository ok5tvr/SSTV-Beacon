# OK0BPL SSTV Beacon – Radyně
**v0.2.0 / experimentální firmware OK5TVR** pro ESP32-S3 N16R8 + OV5640 a jediný Ai-Thinker Ra-02 (SX1278). Robot 36 (320 × 240), DTMF přes FEI, webová správa, bez microSD. Projekt navazuje na vlastní SSTV terminál [OK5TVR](https://github.com/ok5tvr/esp32-lora-aprs-terminal).

## Princip
1. Ra-02 je v přímém FSK RX režimu, nikoli LoRa. FEI 0x1D/0x1E se čte jako podepsaná 16bit hodnota tempem 6 250 Hz.
2. DTMF Goertzel: 8 frekvencí, 40ms okna, dvě shodná okna, kontrola poměru obou tónů a jejich dominance. RSSI brána; předdefinované veřejné volání `*36#`.
3. Po ukončení nosné a 2 s klidu pořídí novou fotografii, změří teplotu DS18B20 a doplní OK0BPL, RADYNE/JN69RQ a čas UTC (jen při synchronizaci).
4. Vrátí se do RX, znovu čeká 2 s na volný kanál, pak po povolení TX odešle Robot 36 v přímé FSK modulaci. DIO2 je při RX vstup a při TX výstup. Přibližná délka obrazu 36,91 s. Návrat do RX, standardní odstup mezi vysíláními 180 s. Po 30 s čekání se požadavek ruší.
5. Nevysílá periodicky ani po restartu. DTMF nevyžaduje LoRa vysílač ani druhý RF modul.

## Zapojení
ESP32-S3 N16R8 + OV5640 Drátek.cz 1786001451 – pinout je návrh podle dříve dohledané mapy desky, fyzicky **neověřený**. Zkontrolujte konkrétní revizi a spojitost před připojením.

| Ra-02 | ESP32-S3 |
|---|---|
| 3.3V | stabilní 3.3V, zdroj s rezervou pro TX; lokální 100 nF + 47–100 µF |
| GND | GND |
| SCK | 42 |
| MOSI | 41 |
| MISO | 14 |
| NSS | 47 |
| RESET | 48 |
| DIO2 | 21 |
| ANT | 50Ω anténa / zátěž pro 70 cm |
| DIO0, DIO1, DIO3–5 | nezapojeny |

GPIO48 může být připojen také ke vstupu RGB LED na desce; není použit jako LED firmwarem. GPIO2 může mít LED. OLED SSD1306 128×64 I2C 0x3C (volitelné): SDA GPIO1, SCL GPIO2, GND, 3.3V. Kamera SCCB na I2C1 dle výchozí konfigurace esp32-camera; OLED na I2C0. Ověřit při prvním spuštění.
DS18B20: DATA GPIO40, odpor 4,7 kΩ na 3,3 V; VDD 3,3 V; GND. GPIO40 je původní SD D0, proto **nevkládat SD kartu** a ověřit, že SD slot či jeho obvody nebrání 1-Wire. Volitelné tlačítko BOOT GPIO0: krátký stisk za běhu pořídí snímek (nevysílá), dlouhý stisk (1,5 s) zobrazí údaje Wi-Fi na OLED. Nedržet během resetu.
OV5640: XCLK15 PCLK13 VSYNC6 HREF7 SCCB4/5, D0–D7 = 11,9,8,10,12,18,17,16. Interní kamera se nepřepojuje. PWDN/RESET předpoklad -1. Veškeré obrazy v PSRAM; žádný souborový systém ani microSD.

## Sestavení (PlatformIO)
```bash
pio run -e rx_test
pio run -e rx_test -t upload
pio device monitor -b 115200
```
`rx_test` napevno zakazuje RF vysílání; validní DTMF spustí pouze fotografii. Sériový monitor přes UART (USB CDC off) ukazuje DTMF, RSSI, RMS a důvěru detektoru. Na desce s USB pouze nativním CDC může být nutné upravit flag ARDUINO_USB_CDC_ON_BOOT a monitorovací port.

Pro laboratorní ověření TX výhradně na 50Ω zátěži / stíněném testu:
```bash
pio run -e bench_tx
pio run -e bench_tx -t upload
```
Z bezpečnostních důvodů TX vyžaduje ruční uložení frekvence ve webu a ruční povolení TX po každém restartu. 434.500 MHz je **počáteční RX testovací hodnota**, nikoli doporučení či koordinovaná frekvence. Před nasazením ověřit koordinaci, oprávnění OK0BPL a umístění majáku. Modul používá 2 dBm jako nízký výkon pro test; měřit skutečný výkon a spektrum. Nepoužívat bez vhodné zátěže.

## Web
Při prvním spuštění se generuje heslo a uloží do NVS. Sériový monitor vypíše AP `OK0BPL-xxxx`, IP a heslo. Připojit se k AP a otevřít http://192.168.4.1/ – uživatel admin, stejné heslo jako AP. Basic Auth + náhodný CSRF token. Lokální síť/AP pouze: žádné vystavení veřejnému internetu, HTTP není šifrované. Nastavení frekvence, RSSI prahu a intervalu uloženo v NVS. Volitelná Wi-Fi STA a NTP, aplikace nastavení po restartu. Náhled BMP 320×240, poslední DTMF, počet validních příkazů, RSSI, ztracené vzorky, teplota, stav.
Při časově kritickém TX firmware neobsluhuje HTTP; web se automaticky připojí po vysílání. Bez NTP se zobrazí UTC --:--; bez čidla N/A. Po resetu se ztrácí snímek, počítadla a stav povolení TX.

## Kamera a nastavení (v0.2)
V části Kamera web obsahuje přepínač RGB565/JPEG, XCLK 10/20 MHz, JPEG kvalitu 10–40 (nižší číslo = vyšší kvalita), jas/kontrast/saturaci -2 až +2, předvolby vyvážení bílé (včetně automatické), automatickou nebo ruční expozici a zisk, zrcadlení/převrácení, otočení 0/90/180/270° a volitelnou korekci prohozených R/B kanálů. Otočení o 90°/270° zachová poměr stran a vloží snímek 180×240 do středu 320×240. Konfigurace se validuje, uloží jako verzovaný záznam v NVS a aplikuje okamžitě reinicializací kamery. Při chybě nastavení firmware zkusí obnovit předchozí konfiguraci. Zakázat TX a počkat na volný kanál; během reinicializace je RX krátkodobě pozastaven. Pokud rádio není detekováno, ruční test kamery je stále dostupný bez RF TX.

V obou režimech vzniká totožný druh RGB565 bufferu pro Robot36 a náhled BMP. JPEG se kontroluje na rozlišení 320×240 a dekóduje přes fmt2rgb888 do PSRAM (dalších 225 KiB); převádí se BGR bajty na RGB565. Pořízení snímku kontroluje formát a velikost. Diagnostika uvádí PID senzoru, jeho stav, počet úspěšných a chybných snímků, poslední velikost a dobu snímání/dekódování, volnou PSRAM a stav AF. Po chybě zůstane poslední platný webový snímek.

Autofocus je experimentální, výchozí stav vypnuto. Používá [ESP32-OV5640-AF 0.1.1](https://github.com/0015/ESP32-OV5640-AF) (MIT), pouze pokud PID odpovídá OV5640. Úspěšné načtení AF firmware neprokazuje, že motor objektivu je napájen a skutečně ostří. Není zapotřebí měnit zapojení bez ověření konkrétního modulu. Při potížích vypnout AF. Nastavení „Výchozí hodnoty“ ve webu vyplní formulář; změny se použijí až po potvrzení.

## OLED (volitelný)
SSD1306 128×64 na adrese 0x3C je automaticky detekován. Bez displeje ostatní funkce fungují.
Po startu se na 30 s zobrazí SSID vlastního AP, jeho IP, uživatel admin, generované heslo (stejné pro AP i web) a IP v místní síti, pokud je ESP32 připojeno k routeru. Běžná obrazovka zobrazuje stav RX, frekvenci, RSSI, poslední DTMF, teplotu a obě IP adresy. Heslo se znovu zobrazí při podržení BOOT 1,5 s; krátký stisk pořizuje snímek. Heslo routeru se nezobrazuje. Aktualizace OLED se odkládají během obsazeného kanálu a TX, aby nenarušovaly FEI a SSTV; proto se změna obrazovky může opozdit. Po každé změně se odesílá jen nový obsah.

## Oživení FEI a TX
- Začít s RX-only firmwarem, ověřit sériový výpis kamery (OV5640 PID 0x5640), obrázek, správné barvy a teplotu.
- Nastavit do Baofengu shodnou schválenou testovací frekvenci, nízký výkon a NFM; stisknout PTT, zadat `*36#` s tóny přibližně 150–250 ms, uvolnit PTT. Na monitoru má být zobrazen každý znak a požadavek. Nastavit RSSI práh podle místního šumu. Při RX testu se nesmí objevit RF TX.
- FEI je experimentální: neznáme skutečnou šířku audio pásma, aktualizaci FEI a jitter konkrétní sestavy. DTMF synteticky otestován, nikoli přes skutečné rádio. Pokud více sousedních vzorků opakuje FEI, bude nutné upravit bit rate/RxBw nebo detekční okna.
- TX testovat nejdříve s barevnými pruhy a SDR/analogovou FM stanicí + Robot36 nebo MMSSTV. Ověřit VIS 8, 320×240, barvy, zdvih, sinusový charakter demodulovaného signálu, spektrum a dobu TX. Přímá FSK vytváří obdélníkový průběh; není zaručena kvalita jako u klasického FM mikrofonního vstupu. Časovač 25 µs je softwarový, jitter může poškodit obraz. Vysílání ukončuje obsluha timeru a hlavní watchdog. Není to certifikovaný časovač ani produkční maják.
- Tlačítko Zakázat TX blokuje další vysílání, během běžícího TX není web obsluhován. Odpojení napájení je nouzové zastavení.
- V terénu vyžaduje validaci falešných aktivací, synchronizace, chování při ztrátě Wi-Fi a restartu a dlouhodobý test. Není hotový firmware pro bezobslužný provoz.

## Testy a CI
```sh
g++ -std=c++17 -O2 -Iinclude tests/test.cpp -o /tmp/beacon-tests && /tmp/beacon-tests
```
Test pokrývá všech 16 DTMF, příkaz, timeout, odmítnutí jednoho tónu, rozsah tónů a časování Robot36. GitHub Actions po publikaci spustí také obě PlatformIO konfigurace. Lokálně byl proveden pouze test na PC, nikoli sestavení pro ESP32 ani hardware.
