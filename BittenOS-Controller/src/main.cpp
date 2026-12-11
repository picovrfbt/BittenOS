//Make sure you have everything connected by the schematic in the repository and set these defines correctly!

#define micMode "I2S" //"I2S" for a digital mic (SPH0645, INMP441), "ANALOG" for one on the ADC (MAX4466, MAX9814)
//Digital mic on I2S. An analog mic shares the 3V3 rail with fourteen MAX7219s pulsing current, and
//amplifies whatever noise that puts on it; a digital mic converts sound inside its own package and
//sends numbers, so none of that reaches the signal. Pins are in the order the GY-SPH0645 board
//prints them (BCLK, DOUT, LRCL), so the wires run straight across without crossing.
#define MIC_BCLK 4    //board pad BCLK
#define MIC_DOUT 5    //board pad DOUT, data into the ESP
#define MIC_LRCL 6    //board pad LRCL (word select)
#define MIC_I2S_RATE 16000
//The SPH0645 puts 18 bits of real data at the top of a 32-bit slot. This shift only sets the scale
//the numbers come out at; Noise floor and Range are measured, so they absorb whatever it is. Raise
//it if swings read in the tens of thousands, lower it if they read in single digits.
#define MIC_I2S_SHIFT 20
//Voice streaming takes the same words at their full 18 bits instead, because >>20 leaves about
//twelve bits - all a level meter needs, but audible as hiss on a voice.
#define MIC_STREAM_SHIFT 14
#define MIC_STREAM_RATE MIC_I2S_RATE   //what the page is told to play it back at
#define MICpin ADC_CHANNEL_3 //Analog microphone, GPIO 4 (ADC1, the set WiFi doesn't use)
#define T_in 2 //Output from Touch Sensor (for KY-032, Capac)
#define T_en 42 //Enable pin to Touch Sensor (for KY-032)
//Was GPIO 5, which the digital mic uses for DOUT - the two could never be fitted at once. Moved to
//8 (J1 pin 12), which nothing else claims.
#define DATA_PIN_EARS 8  //Ears(Blush) (from outer to inner, POV-right cheek, (if blush: from top to bottom, right cheek nearest to ear first))
#define DATA_PIN_VISOR 7 //Face (right cheek, left segment of eye first)
#define I2C_SDA 9 //SDA for Gyro, OLED, INA219, ToF, J1 pin 15
#define I2C_SCL 10 //SCL for Gyro, OLED, INA219, ToF, J1 pin 16
//Panel pads read CLK, CS, DIN, VCC, GND down the board, and so do J1 pins 18 to 22 (GPIO 12, 13,
//14, then 5V and GND). Wiring them in that order makes the loom one straight five-way ribbon with
//nothing crossing and no gap before power. GPIO 13 came free when the fan went.
#define MAX_CLK 12 //Clock for MAX72xx matrixes, J1 pin 18
#define MAX_CS 13 //ChipSelect for MAX72xx matrixes, J1 pin 19
#define MAX_MOSI 14 //Data for MAX72xx matrixes, J1 pin 20
#define animBtn 21 //Momentary button: short press = next face, hold 1.5s = displays off/on
#define animBtnGnd 47 //Driven LOW as the button's ground, so both button wires sit on neighbouring pins (47 is next to 21)

#define visorType "MAX72XX" // What displays are you using? (WS2812 or MAX72XX so far)
#define HARDWARE_TYPE MD_MAX72XX::PAROLA_HW //flip up-down: ::DR1CR0RR1_HW , flip left-right: ::PAROLA_HW , flip both: ::ICSTATION_HW
//The most boops the sass rule can be asked to look back over. Up here because the settings
//endpoint clamps against it, and that sits well above the boop code.
#define SASS_HISTORY 10
#define MATRIXESNUM 14 // How many matrices for visor? 14 (FurBitten 14-string: 2x eye, 4x maw, 1x nose per side)
#define FADESTEPS 4 //how many steps when fading between frames? (0=disabled; only for WS2812 displays)

bool earPresent = false; // Are you using ear leds?
#define earLedsNum 74 // How many? (74 or 32 rn)

bool blushPresent = false; // Are you using blush leds?
#define blushLedsNum 8 // How many? (might crash under 8)
bool useRGBblush = true; //Swaps red-green for RGB strip

bool INApresent = false; //Are you using INA219?

#define boopMode "APDS9930" //"KY-032", "Capac" (boop when HIGH), "APDS9960", "APDS9930", "VL53L1X", or empty for none
//The APDS-9930 and APDS-9960 are different chips that both answer on 0x39. The Adafruit
//APDS9960 library checks the device ID and refuses a 9930, so the 9930 has its own small
//driver below - it only needs proximity. A 9930 has no gesture engine; it does have ambient
//light, so auto-brightness would still be possible on one.

#define revertTilt 8000 //The maximum time that animation caused by tilt gets shown (used as if tilt bugs out etc)

#define oldMatrixFix false //fix for Legacy WS2812B-2020 matrix

#define oledAddr 60 //define oled on address 0x3c

//--------------------------------//No touching after this!

#include <Arduino.h>

#include "esp_adc/adc_oneshot.h"
adc_oneshot_unit_handle_t adc_handle;

#define earTypeSize 6
#define visTypeSize 2
String earTypes[earTypeSize] = {"custom","rainbow","white_noise","corner_sabers","custom_glow","none"}; //available ear type animations
String visorTypes[visTypeSize] = {"custom","all_rainbow"}; //available visor type animations
String vTAcro[visTypeSize] = {"cust","rnbw"}; //OLED acronyms for visor type animations

#include <ezButton.h>
ezButton hwBtn(animBtn);

#include <StreamUtils.h>
#include <sstream>
#define FASTLED_ESP8266_RAW_PIN_ORDER
//#define FASTLED_RMT5 = 0 //doesnt compile
#define FASTLED_ESP32_FLASH_LOCK 1
#include <FastLED.h>
#include "esp_cpu.h"          //cycle counter, for the hand-timed WS2812 on the cheek strip
#include "soc/gpio_struct.h"  //out_w1ts / out_w1tc: setting a pin through the register, not digitalWrite
#define ARDUINOJSON_USE_DOUBLE 0
#include <ArduinoJson.h>

#define CONFIG_LITTLEFS_SPIFFS_COMPAT 1
#include <LittleFS.h>

#include "fileOp.h" //CRC + Config variables store/save/load/default
#include "version.h" //BITTENOS_FW, for updates from the app
Config cfg;

#include "misc.h" //Misc/helping functions (lower case: the file is misc.h, and Linux and macOS care)

#include "oled.h"
#include "screen.h"
#include "screen_font.h"   //the 5x7 font, shared by the status screen and quick phrases
#include "driver/i2s_std.h"
SSDOLED oled;

#include "SparkFun_BMI270_Arduino_Library.h"
#include <Wire.h>
BMI270 imu; //tilt sensor, shares the I2C bus (SDA 8, SCL 9) with the boop sensor
float accelX = 0, accelY = 0, accelZ = 0; //latest accelerometer reading in g, updated by readAccel() in loop()

bool imuBegin() { //the I2C address depends on the board's SDO pin
  if(imu.beginI2C(BMI2_I2C_PRIM_ADDR) == BMI2_OK) return true; //0x68
  return imu.beginI2C(BMI2_I2C_SEC_ADDR) == BMI2_OK;           //0x69
}

//A working accelerometer never reads exactly the same three numbers twice in a row for long: its
//own noise moves the last bits even on a table. Frozen numbers mean a sensor that answers but has
//stopped measuring, which the I2C check alone can't see.
uint32_t tiltVaryAt = 0;
bool tiltStuck = false;

bool readAccel() { //false if the sensor didn't answer; loop() counts those and gives up on it
  if(imu.getSensorData() != BMI2_OK) return false;
  if(imu.data.accelX != accelX || imu.data.accelY != accelY || imu.data.accelZ != accelZ) {
    tiltVaryAt = millis();
    tiltStuck = false;
  }
  accelX = imu.data.accelX;
  accelY = imu.data.accelY;
  accelZ = imu.data.accelZ;
  return true;
}

#include <Adafruit_INA219.h> //edited library in this sketch (replace 0.1R with 0.03R resistor on the board)
Adafruit_INA219 ina219;

#include "Adafruit_APDS9960.h"
Adafruit_APDS9960 apds;

int apdsprox = 0; //latest proximity (0-255, higher = closer), read by loop() every 100 ms
uint8_t imuFails = 0, apdsFails = 0;   //reads in a row that got nothing back
//The boop sensor's last raw readings, to notice one stuck on a single value. Proximity alone can sit
//still in a still room, so the light reading has to have frozen with it before it counts.
int boopLastRaw = -1, boopLastAls = -1;
uint32_t boopVaryAt = 0;
bool boopStuck = false;
volatile bool boopCalRequest = false;  //set by /boopcal, done on the loop task
int boopRawBuf[5] = {0, 0, 0, 0, 0};   //the last five raw readings, for a median
uint8_t boopRawIdx = 0;
float boopFloor = -1;                  //the tracked resting level; -1 until the first reading
uint8_t boopOver = 0, boopUnder = 0;   //checks in a row above the trigger / below the release
//How often the proximity is read and the boop logic runs. The APDS-9930 converts a proximity
//reading in 2.72 ms (PTIME 0xFF), so the old 100 ms was all firmware: median of five plus three
//confirmations at that rate meant a boop could take most of a second to register. At 30 ms the same
//counts - same rejection of stray readings - come to about a fifth of that.
#define BOOP_POLL_MS 30
//How many readings in a row end a boop. Starting one is cfg.boopConfirm, set on the page, and
//five is the default for a reason: sampling faster means more chances per hour for stray readings
//to line up even though the rejection per sample is unchanged. Simulated over six hours, 30 ms
//with three gave 1.03 false boops an hour against 0.37 at the old 100 ms, while five gave none and
//still registers a tap in about 210 ms rather than 500. Lower it for a quicker boop at the cost of
//the odd false one; raise it if the mask boops itself.
#define BOOP_RELEASE 5
unsigned long lastProxAt = 0, lastFloorAt = 0;

inline bool boopIs(const char *m) { return strcmp(boopMode, m) == 0; }
inline bool boopIsApds() { return boopIs("APDS9960") || boopIs("APDS9930"); }

//defined further down, but the APDS-9930 driver below needs them first
void logPrint(const char *str);
void logPrint(const String &str);
bool apdsStart();
extern bool booping;
extern bool speaking;
extern bool FdisplayVisor;     //set when panels have been written and need flushing
//Repaints the frame that is already showing. The warm-up needs this to paint over its own tearing:
//instantReload would do it, but the renderer reads that as "advance to the next frame", which ate
//the loading bar a frame at a time.
void setAllVisor(struct CRGB *ledArray, long ledColor, int visorFrame);
extern int micVolume;          //0-100, how loud it is against the Speech range
extern float finalMicAvg;      //the raw smoothed mic reading, for the level meter
extern String blinkCachedAnim; //which face the blink rule was last worked out for
extern int btnNum;             //which face the button last stepped to

//--------------------------------//APDS-9930: proximity only, straight at the registers
#define apds9930Addr 0x39
bool apds9930Write(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(apds9930Addr);
  Wire.write(0x80 | reg);                       //command byte, repeated-byte protocol
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

int apds9930Read8(uint8_t reg) {
  Wire.beginTransmission(apds9930Addr);
  Wire.write(0x80 | reg);
  if(Wire.endTransmission() != 0) return -1;
  if(Wire.requestFrom(apds9930Addr, 1) != 1) return -1;
  return Wire.read();
}

int apds9930Read16(uint8_t reg) { //-1 if it didn't answer
  Wire.beginTransmission(apds9930Addr);
  Wire.write(0xA0 | reg);                       //auto-increment, low byte then high
  if(Wire.endTransmission() != 0) return -1;
  if(Wire.requestFrom(apds9930Addr, 2) != 2) return -1;
  int lo = Wire.read(), hi = Wire.read();
  return lo | (hi << 8);
}

int apds9930Prox() { //0-255, higher = closer; -1 if it didn't answer
  int v = apds9930Read16(0x18);                 //PDATA, 10-bit 0-1023
  if(v < 0) return -1;
  return v >= 1023 ? 255 : (v >> 2);
}

//Ambient light, both channels: CH0 sees visible and infrared, CH1 mostly infrared. No lux is
//worked out from them, because the usual formula assumes a normal mix of light and a tinted
//visor passes infrared far better than visible, which throws it right off. The two raw numbers
//and the ratio between them are what actually says what the visor is doing.
int alsCh0 = -1, alsCh1 = -1;

//Shadow check for boops. A paw close enough to boop blocks the light reaching the sensor, while
//a stray proximity reading doesn't change the light at all, so when there is light to block a
//boop must also darken it. "Normal" light follows brighter quickly (lights on, paw gone) and
//darker slowly (walking into a dim room), so a paw arriving over half a second barely moves it.
//Too dark to cast a shadow - night, a dark room - and boops go on proximity alone.
#define LIGHT_MIN 20                       //normal CH0 below this: too dark for the shadow check
float lightNormal = -1;                    //-1 until the first reading
int shadeNow = 0;                          //percent darker than normal
uint8_t shadeBuf[10] = {0};                //the last second of shade, as the shadow leads the reading a little
uint8_t shadeIdx = 0;
uint16_t boopsIgnored = 0;                 //proximity said boop but nothing shaded the sensor
bool boopIgnoreLogged = false;

int shadeRecent() {                        //darkest shade in the last second
  int m = 0;
  for(int i = 0; i < 10; i++) if(shadeBuf[i] > m) m = shadeBuf[i];
  return m;
}

bool apds9930Start() {
  Wire.beginTransmission(apds9930Addr);
  if(Wire.endTransmission() != 0) return false; //nothing answering at 0x39 at all
  int id = apds9930Read8(0x12);                 //0x39 on a genuine one. Logged, not enforced:
  logPrint("[I] 0x39 answered, ID 0x" + String(id, HEX));  //a strict ID check is what rejects clones
  apds9930Write(0x00, 0x00);                    //ENABLE: off while it's configured
  apds9930Write(0x01, 0xDB);                    //ATIME: about 100 ms of light gathering
  apds9930Write(0x02, 0xFF);                    //PTIME
  apds9930Write(0x0E, 0x08);                    //PPULSE: 8 pulses
  apds9930Write(0x0F, 0x22);                    //CONTROL: 100mA, CH1 diode, 1x prox, 8x light
  apds9930Write(0x00, 0x07);                    //ENABLE: power on + proximity + ambient light
  delay(12);
  return apds9930Prox() >= 0;
}

bool boopSensorStart() { return boopIs("APDS9930") ? apds9930Start() : apdsStart(); }

//A sensor behind a visor always sees its own IR bouncing off the inside of it, so the resting
//reading is never zero, and it wanders as the mask warms up or the visor shifts. So the resting
//level is tracked (see where the readings come in, in loop()) and a boop is how far above it the
//reading is, rather than the raw number against a fixed threshold.
int boopSignal() {
  if(boopFloor < 0) return 0;
  int v = apdsprox - (int)(boopFloor + 0.5f);
  return v < 0 ? 0 : v;
}

int boopReadProx() { //whichever chip is fitted, as 0-255 with higher meaning closer
  if(boopIs("APDS9930")) return apds9930Prox();   //-1 if it didn't answer, handled by the caller
  return apds.readProximity();
}

String i2cFound = "";   //what answered on the I2C bus, refreshed while the boop sensor is missing

//The bus is swept a few addresses per loop pass rather than all at once - a full sweep in one
//go stalls the animation for tens of milliseconds - and the sweep repeats every 10 s. Anything
//that stops answering is marked missing, which sets the retries below going, so a sensor can be
//knocked loose and plugged back in without restarting the mask.
uint8_t i2cProbe = 1;
bool i2cScanning = true;
String i2cBuild = "";
unsigned long lastI2CStep = 0, lastI2CDone = 0;
bool i2cFresh = false;    //a sweep just finished, so its result hasn't been acted on yet

void i2cScanStep() { //loop task only - the web page reads the cached string, it never touches the bus
  if(!i2cScanning) {
    if(millis() - lastI2CDone >= 10000) { i2cScanning = true; i2cProbe = 1; i2cBuild = ""; }
    return;
  }
  if(millis() - lastI2CStep < 5) return;
  lastI2CStep = millis();
  for(uint8_t n = 0; n < 4 && i2cProbe <= 126; n++, i2cProbe++) {
    Wire.beginTransmission(i2cProbe);
    if(Wire.endTransmission() == 0) {
      if(i2cBuild != "") i2cBuild += " ";
      i2cBuild += "0x" + String(i2cProbe, HEX);
    }
  }
  if(i2cProbe > 126) {
    i2cFound = (i2cBuild == "") ? "none" : i2cBuild;
    i2cScanning = false;
    lastI2CDone = millis();
    i2cFresh = true;              //loop() compares it against what should be there
  }
}

bool apdsStart() { //proximity only, with the pulse setting the boop threshold is tuned for
  if(!apds.begin()) return false;
  apds.enableProximity(true);
  apds.setProxPulse(APDS9960_PPULSELEN_8US, 8);
  return true;
}

#include "Adafruit_VL53L1X.h"
Adafruit_VL53L1X vl53;

//--------------------------------//realtime logger
#define LOG_BUFFER_SIZE (50 * 1024)  // 50 KB

char *logBuffer = nullptr;
size_t logIndex = 0;

void logPrint(const char *str) {
  Serial.println(str);
  if (!logBuffer) return;
  size_t len = strlen(str);
  size_t needed = len + 1; //newline
  if (logIndex + needed >= LOG_BUFFER_SIZE) {
    logIndex = 0;
    logBuffer[0] = '\0';
  }
  memcpy(logBuffer + logIndex, str, len);
  logIndex += len;
  logBuffer[logIndex++] = '\n';
  logBuffer[logIndex] = '\0';
}

inline void logPrint(const __FlashStringHelper *str) {
  logPrint((const char*)str);
}

void logPrint(const String &str) {
    logPrint(str.c_str());
}

//--------------------------------//HEALTH: is every part that is switched on actually working?
//Each part is checked only while something uses it, so a sensor you never fitted or switched off is
//never an error. A part that stops working is retried quietly; only a problem that is still there
//after HEALTH_WARN_MS is told about - a loose wire that comes back on its own never bothers you. The
//warning goes three ways: a one-off message across the inside screen, an icon that stays in its
//corner until the part is back, and healthSeq going up, which the app turns into a notification.
enum : uint8_t { HP_MIC, HP_BOOP, HP_TILT, HP_SCREEN, HP_COUNT };
const char *const healthIds[HP_COUNT]   = {"mic", "boop", "tilt", "screen"};
const char *const healthNames[HP_COUNT] = {"Mic", "Boop sensor", "Tilt sensor", "Inside screen"};
const char *const healthShout[HP_COUNT] = {"MIC", "BOOP SENSOR", "TILT SENSOR", "SCREEN"};
#define HEALTH_WARN_MS 8000
struct HealthPart {
  uint8_t st = 0;          //0 not checked (nothing uses it), 1 working, 2 a problem
  bool warned = false;     //the problem has lasted long enough to be told about
  uint32_t badSince = 0;
  uint16_t retries = 0;    //restarts tried since it went wrong
  const char *why = "";    //always a string literal, so the web task can read it safely
};
HealthPart health[HP_COUNT];
volatile uint16_t healthSeq = 0;           //goes up once per new warning, for the app's notification

#define HEALTH_EVENTS 12                   //the last few things that went wrong or came back
struct HealthEvent { uint32_t at; String text; bool bad; };
HealthEvent healthEv[HEALTH_EVENTS];
uint8_t healthEvNext = 0, healthEvCount = 0;
//The inside screen's one-off message: three lines, shown until healthMsgUntil
String healthMsg[3];
uint32_t healthMsgUntil = 0;
bool healthMsgPending = false;
//What the web task reads. Built on the loop task under this lock, so a request never sees a String
//halfway through being rewritten.
SemaphoreHandle_t healthMutex = NULL;
String healthJson = "{}";
bool healthDirty = true;

uint32_t healthEvTotal = 0;            //every event ever, so the phone can be sent the new ones

bool healthEvent(const String &text, bool bad) {   //false if it was a repeat, and dropped
  //the same thing again within a minute is the same event, not a new one
  if(healthEvCount) {
    HealthEvent &last = healthEv[(healthEvNext + HEALTH_EVENTS - 1) % HEALTH_EVENTS];
    if(last.text == text && millis() - last.at < 60000) return false;
  }
  healthEv[healthEvNext] = {millis(), text, bad};
  healthEvNext = (healthEvNext + 1) % HEALTH_EVENTS;
  healthEvTotal++;
  if(healthEvCount < HEALTH_EVENTS) healthEvCount++;
  logPrint((bad ? "[E] Health: " : "[I] Health: ") + text);
  healthDirty = true;
  return true;
}

//Something that happens once rather than a part that stays broken: a restart after a crash, a face
//file that will not open. Told about straight away, the same three ways.
void healthAlert(const String &l1, const String &l2, const String &l3, const String &text) {
  if(!healthEvent(text, true)) return;   //a face missing on every boop is one problem, not one a boop
  healthSeq++;
  healthMsg[0] = l1; healthMsg[1] = l2; healthMsg[2] = l3;
  healthMsgPending = true;          //timed from when the screen first shows it
}

void healthSet(uint8_t p, bool checked, bool ok, const char *why) {
  HealthPart &h = health[p];
  uint8_t was = h.st;
  if(!checked) {
    h.st = 0; h.warned = false; h.retries = 0; h.why = "";
  } else if(ok) {
    if(was == 2 && h.warned) healthEvent(String(healthNames[p]) + " is working again", false);
    h.st = 1; h.warned = false; h.retries = 0; h.why = "";
  } else {
    if(was != 2) { h.st = 2; h.badSince = millis(); h.warned = false; h.retries = 0; }
    if(h.why != why) { h.why = why; healthDirty = true; }
    if(!h.warned && millis() - h.badSince >= HEALTH_WARN_MS) {
      h.warned = true;
      healthSeq++;
      healthEvent(String(healthNames[p]) + " " + why, true);
      healthMsg[0] = F("PROBLEM");
      healthMsg[1] = healthShout[p];
      healthMsg[2] = F("NOT WORKING");
      healthMsgPending = true;          //timed from when the screen first shows it
    }
  }
  if(h.st != was) healthDirty = true;
}

bool healthAnyWarned() {
  for(int p = 0; p < HP_COUNT; p++) if(health[p].warned) return true;
  return false;
}

//--------------------------------//web / wifi
#include "WiFi.h"
#include <AsyncUDP.h>          //voice to the app: UDP, because a lost packet should be skipped, not waited for
#include <ESPmDNS.h>
#include "ESPAsyncWebServer.h"
#include <Update.h>
#include <MD5Builder.h>
#include <Preferences.h>
#include "esp_partition.h"
#include "esp_ota_ops.h"

AsyncWebServer server(80);
//The socket's existence is the on switch: a page that opens it is listening, one that closes it or
//walks out of range is not. There is no setting left switched on by mistake.
AsyncWebSocket micWs("/mic.ws");
//Read in micCollect(), which runs often enough that calling micWs.count() there would be wasteful;
//micStreamPump() sets it once a pass instead.
bool micStreamOn = false;
bool phListen = false;                 //dictating a reply to a text: the mic goes to the phone

//The app's voice stream. The app says hello every 300 ms; a peer not heard from in 1.5 s is gone,
//so a phone that walks away or locks up stops costing anything without having to say goodbye.
#define MICUDP_PORT 7373
#define MICUDP_ALIVE_MS 1500
AsyncUDP micUdp;
volatile uint32_t micUdpPeerIp = 0;    //written by the UDP task, read by loop(): plain words, no locking
volatile uint16_t micUdpPeerPort = 0;
volatile uint32_t micUdpHeardAt = 0;
//The soundboard lives on the phone: a button or remote set to "sound" tells every app that has
//been in touch lately, by UDP on its own port, and counts the press in /stats as well so an app
//that missed the packet still catches it on its next poll.
#define SND_PORT 7374
#define SND_SLOTS 24
#define SND_APPS 4
volatile uint32_t sndSeq = 0;           //one more for every sound asked for
volatile int sndSlot = -1;              //and which one it was
uint32_t sndAppIp[SND_APPS] = {0};      //apps that polled /stats lately, and when
uint32_t sndAppAt[SND_APPS] = {0};
void sndNoteApp(uint32_t ip) {
  int slot = 0;
  for(int i = 0; i < SND_APPS; i++) {
    if(sndAppIp[i] == ip) { slot = i; break; }
    if(sndAppAt[i] < sndAppAt[slot]) slot = i;   //otherwise the one heard from longest ago
  }
  sndAppIp[slot] = ip;
  sndAppAt[slot] = millis() | 1;
}
void sndPlay(int slot) {
  sndSlot = slot;
  sndSeq++;
  uint8_t pkt[9] = {'B', 'S', 'N', 'D', 0, 0, 0, 0, (uint8_t)slot};
  uint32_t q = sndSeq;
  memcpy(pkt + 4, &q, 4);
  int sent = 0;
  for(int i = 0; i < SND_APPS; i++) {
    if(!sndAppIp[i] || millis() - sndAppAt[i] > 15000) continue;   //not polled for a while: gone
    IPAddress ip(sndAppIp[i]);
    for(int r = 0; r < 2; r++) micUdp.writeTo(pkt, sizeof(pkt), ip, SND_PORT);   //twice: UDP may drop one
    sent++;
  }
  logPrint("[I] Sound " + String(slot + 1) + " to " + String(sent) + (sent == 1 ? " app" : " apps"));
}
bool micUdpAlive() { return micUdpPeerIp && micUdpHeardAt && (millis() - micUdpHeardAt) < MICUDP_ALIVE_MS; }

//--------------------------------//Config vars
bool instantReload = false, oledInitDone = false, tiltInitDone = false, getfilesProper = true, ToFInitDone = false;
bool brightnessDirty = false; //set by /brightness, applied to the panels in loop()
bool displayOn = true, displayDirty = false; //set by /display; panels stay powered down until turned back on (not saved)
bool sleeping = false; //the sleeping face is showing
//Mouth bob: lift the mouth panels one row every so often, so a still face has a bit of life.
//Done here rather than in the animations so it can be switched on and off while running, and
//so it works on any face - the mouth panels are the ones flagged isMouth, as speech uses.
bool bobUp = false;
#define bobPeriod 1100   //ms between lifts
#define bobLift    220   //ms the mouth stays lifted
//Boop counter: the running total pops up over the nose after a boop. Panel numbers are this
//mask's layout (data/visType.txt): t7 is the left nose, t6 the right. Kept in the firmware
//rather than the animations so it works over whatever face is showing.
#define noseLeftPanel  7
#define noseRightPanel 6
unsigned long boopShownAt = 0;
int lastBoopPhase = -2;
bool boopCountDirty = false;
bool milestoneBoop = false;     //this boop hit the milestone, so it played the special face
unsigned long boopCountSaved = 0;
volatile int8_t sleepRequest = 0; //from /sleep: 1 = sleep now, -1 = wake, 0 = nothing
volatile int8_t phraseRequest = -1; //from /phrase: the slot to show, -1 = nothing
//Clock. The ESP has no battery-backed clock and no internet, so it cannot know the time by itself:
//whichever phone opens the page tells it, and it counts on from there. That means the time is right
//until the next restart, and unknown again after one until a phone visits.
volatile uint32_t clockSetTo = 0;        //minutes past midnight the phone last reported
volatile unsigned long clockSetAt = 0;   //millis() when it said so
volatile bool clockIs24 = false;         //the phone's own preference, so it matches what you are used to
bool clockKnown() { return clockSetAt != 0; }

//Minutes past midnight now, counting on from whenever the phone last told us
int clockMinutesNow() {
  if(!clockKnown()) return -1;
  unsigned long gone = (millis() - clockSetAt) / 60000UL;
  return (int)((clockSetTo + gone) % 1440);
}
//Sleep easing: dim over the last few seconds before dropping off, come back gently rather than
//snapping to full, and after a long enough sleep shut the panels off entirely if that is switched on.
unsigned long sleepDeepAt = 0;
bool sleepDeepDone = false;
unsigned long stillSince = 0; //when the mask last moved
float stillX = 0, stillY = 0, stillZ = 0; //what "not moving" currently looks like
uint8_t moveSamples = 0; //readings in a row over the threshold, so a single noisy one can't wake it
String wakeAnim = ""; //the face to go back to when it wakes
//Face transitions (loop task only): dip the panels dark, swap the face where the cut can't be seen, bring them back.
//The MAX7219 chain runs in wiring order, not the order the panels sit on the face, so a wipe would sweep raggedly;
//dimming is global, so it looks the same whatever the layout.
uint8_t transPhase = 0;                 //0 = idle, 1 = going dark, 2 = coming back
int8_t transLevel = 0;                  //panel intensity while the dip runs
unsigned long transLastStep = 0;
uint16_t transStepMs = 16;              //ms per intensity step, worked out from cfg.transMs when a dip starts
String transAnim = "", transPost = "";  //the face waiting for the bottom of the dip
//Auto-brightness (loop task only): sets the panel brightness from the APDS-9930's light sensor.
//The panels shine into the sensor, so a reading with them on partly measures themselves. Three ways
//round that, picked in Settings:
//  blank  - every so often, switch the panels off for a moment and read the room without them
//  live   - no blink: a smoothed reading with the panels on, which the panels' own glow skews
//  hybrid - watch the live reading, which is free, and only blank when it says the light changed
#define BLANK_MS 240                    //the light integrates for ~100 ms; two cycles make sure one fits in the dark
int8_t autoLevel = -1;                  //the brightness auto-brightness wants; -1 until it has a reading
int8_t autoShown = -1;                  //what the panels are at, stepping toward autoLevel
int ambient = -1;                       //the reading brightness was last set from
float ambientLive = -1;                 //smoothed reading with the panels on
float liveAtBlank = -1;                 //ambientLive when the last blank reading was taken, for hybrid
bool blanking = false;
volatile bool autoBriMeasureReq = false; //from the web page: look now
unsigned long blankStart = 0, alsSkipUntil = 0, lastMeasureAt = 0, autoLastCheck = 0, autoLastStep = 0;
uint8_t hybridSkips = 0;                //hybrid checks in a row that didn't need a blank
int visorBright() { return (cfg.autoBriEna && autoShown >= 0) ? autoShown : cfg.bVisor; }
void autoBrightnessStep();
static float stripAmbientScale();   //defined with the rest of the strip, used by /stats above it
//Status screen: drawn from /screen.json, the layout the on-board designer saves. With a layout in
//place it owns the screen; without one, the original face-name screen is used instead.
uint8_t screenBuf[128 * 8], screenPrev[128 * 8];
bool screenPrevValid = false;
void screenSend(uint8_t pages);     //hands screenBuf to the sender on the other core; bit n = page n
void screenPush();                  //sends just the rows of screenBuf that changed
static TaskHandle_t screenTaskH = nullptr;
static volatile uint32_t screenSendMaxUs = 0;   //longest single send, for the rave log
static void screenTaskStart();
unsigned long lastScreenDraw = 0;
//Which page the screen is on. Pages marked "always" are the rotation, stepped by the button or the
//cycle timer; a page with a condition takes over while that condition holds and can linger after.
int screenManualPage = 0;           //where the rotation is, among the always pages
int screenShownPage = -1;           //what is actually on the screen now
unsigned long screenCycleAt = 0;    //when the rotation last stepped
unsigned long screenTakeoverUntil = 0; //a takeover page lingers until here
int screenTakeoverPage = -1;
volatile bool screenReloadReq = false;   //set by /savescreen
volatile bool oledFlipReq = false;       //set when Upside down is changed
volatile bool wakeFlickReq = false;      //from /wakeflick: play the warm-up now
volatile bool bootReplayReq = false;     //play the startup bar and warm-up again, on demand
//From the ESP-NOW remote. Its packets arrive on the WiFi task, which must not touch the panels
//or the filesystem, so a press is left here for loop() to act on - the same way BLE does it.
volatile int8_t rmtBtnReq = -1;          //button index waiting to be acted on
volatile uint8_t rmtEvtReq = 0;          //0 press, 1 hold, 2 double tap
volatile bool rmtPairedReq = false;      //a remote just paired: save the config from loop()
volatile bool rmtInfoReq = false;        //tell the remote which gestures are configured
//What the page shows about the link. The remote is the one thing on the mask with no wire to
//check, so how well it is being heard is worth keeping rather than inferring from whether a
//press worked.
volatile int8_t rmtRssi = 0;             //dBm of the last packet heard; 0 = nothing yet
volatile unsigned long rmtLastAt = 0;    //millis() of the last press, 0 = none since boot
volatile int8_t rmtLastBtn = -1;         //which button it was
volatile uint8_t rmtLastEvt = 0;         //and which gesture
volatile uint32_t rmtHeard = 0;          //presses that arrived
volatile uint32_t rmtLost = 0;           //presses that did not, counted from gaps in the sequence
bool bootFlickPending = false;           //switched on: warm up as soon as the first frame is drawn
bool bootBarHandover = false;            //the startup bar is playing; arm the warm-up when it ends
bool bootBarBlanked = false;             //panels held dark until the bar's own first frame is in them
unsigned long bootBlankAt = 0;           //when that blanking started, so it cannot last forever
#define EGG_GAP_MS 450               //longer than this between presses and the burst starts over
//Dino game: the flags live up here because /dino and doButtonAction both sit above the game itself
bool dinoActive = false;
volatile bool dinoStartReq = false, dinoJumpReq = false, dinoStopReq = false;
//Rave mode: the mic drives the maw. Set from the page on the web task, acted on in loop().
bool raveActive = false;
uint8_t raveMode = 1;                     //0 VU bar, 1 spectrum
bool raveUseMic = true;                   //off: a made-up groove, and the mic is not read at all
volatile bool raveStartReq = false, raveStopReq = false;
volatile int8_t raveModeReq = -1, raveMicReq = -1;
int dinoScore = 0;

//Slot machine easter egg: same reason, /slots and the button both sit above the machine itself
bool slotActive = false;
volatile bool slotStartReq = false, slotStopReq = false;
//Boop to spin: the machine stays up on the maw with its reels still, and every boop pulls the
//lever. It stays until it is switched off, so the wearer can leave it out like a game at a table.
bool slotTable = false;
volatile int8_t slotTableReq = -1;       //from /slots and the button: 1 put it up, 0 take it down
volatile bool slotSpinReq = false;       //a boop, or a press, while the table is up
//The fake low-battery death. Owns the panels like the games do; the strip reads deathRed() for the
//red pulse, and is declared here because stripRender() is written above where the death lives.
bool deathActive = false;
volatile bool deathStartReq = false, deathStopReq = false;
unsigned long deathAt = 0;
bool deathHeldDrawn = false;         //the one dark frame has been pushed, so stop repainting it
String deathBackTo;
float deathRed();
void deathEnd();
int8_t slotOutcome = -1;            //-2 waiting for a first boop, -1 still spinning, 0 no luck, 1 triple sevens
uint8_t slotPos[3] = {0, 0, 0};     //where each reel sits, in pixels down its loop of symbols
//A rapid burst of presses starts an easter egg. The face to come back to is remembered from the
//first press of the burst, not the last, so the faces the burst flicked through are undone too.
uint8_t eggPressCount = 0;
unsigned long eggLastPress = 0;
String eggBackTo = "";
volatile bool oledBrightReq = false;     //set when Screen brightness is changed
void screenTick();
//The inside-screen menu (further down, with the phone code it shares the screen with)
bool menuOpen = false;
void menuOpenNow(); void menuClose(); void menuStep(); void menuGesture();
bool menuButtonStep(bool pressed, bool released);
inline bool oledLegacy(); //the old screen writes, only when no layout is loaded
uint32_t loopCount = 0, loopsPerSec = 0; unsigned long loopRateStart = 0; //loop() runs per second, for the system monitor
uint16_t currentEarsFrame = 0, currentVisorFrame = 0; //frame indexes: scrolling text can have hundreds of frames
uint8_t numOfSegm, numAnimBlush, totalAnims;
uint16_t visorLedsNum = MATRIXESNUM*64;
String currentAnim = "", animToLoad = "", availAnims[50], getfilesCache;
//The boop and tilt faces are reactions laid over the face you picked. oldanim is the face from before
//a tilt, boopoldanim the one from before a boop and tiltFace the tilt face showing. While both are on,
//oldanim holds the face you picked, so whichever ends last can still find its way back to it.
String oldanim, boopoldanim, tiltFace;
bool booping = false, wasTilt = false;
//The face to come back to once the reactions are over. Anything that plays and then returns (a
//phrase, the dino, sleep...) must go back here, not to currentAnim, or it returns to the boop face
//and stays on it, because the boop that would have ended it is over.
String baseFace() {
  if(wasTilt) return oldanim;
  if(booping) return boopoldanim;
  return currentAnim;
}
// Web and BLE requests run on other tasks while loop() draws from visorNow->frames.
// They only queue a load here; loop() does the actual loadAnim() between frames.
String postAnimToLoad = "";
SemaphoreHandle_t animQueueMutex = NULL;
String visorThen = ""; //optional "then" of the current animation: the face to load after one pass (loop task only)
//How loud it is, measured peak to peak.
//The original code took 32 ADC samples as fast as it could - about a millisecond - kept the single
//highest, and subtracted a stored resting level. A millisecond is a fraction of one cycle of a human
//voice, so speech was caught at a random point in its waveform and mostly under-reported, while a
//snap or a knock landed hard whatever the timing. Worse, the stored resting level could drift out of
//step and there was no way back.
//Instead: watch the highest and lowest reading over a 25 ms window and take the difference. That
//spans several cycles of any voice, and the resting level cancels out of a difference entirely, so
//there is nothing left to drift. Loudness is that swing above the room's own noise floor.
#define MIC_WINDOW_MS 25
#define MIC_WIN_LOW  (1 << 30)           //sentinels: I2S samples are signed either side of zero
#define MIC_WIN_HIGH (-(1 << 30))
int micWinMin = MIC_WIN_LOW, micWinMax = MIC_WIN_HIGH; //extremes within the window being collected
unsigned long micWinStart = 0;
float micSwing = 0;                      //latest peak-to-peak, lightly smoothed
float micNoise = 40;                     //the swing of a quiet room, from Measure silence
int micRawMid = 0;                       //middle of the swing: should sit near half the supply if wired right
bool prevSpeechEna = false;

unsigned long micCalUntil = 0;           //Measure silence: the quietest swing in this window is the floor
float micCalFloor = 0;
volatile bool micCalReq = false;

unsigned long micLoudUntil = 0;          //Measure loud: the biggest swing while you talk sets Range
float micLoudPeak = 0;
bool micLoudClipped = false;
volatile bool micLoudReq = false;
uint8_t micGainHint = 0;                 //0 not measured, 1 about right, 2 turn the pot up, 3 turn it down

//Mic test: two seconds of quiet, then three of talking, reported as two plain numbers so "is this
//thing working at all" stops being a matter of interpretation.
uint8_t micTestPhase = 0;                //0 idle, 1 keep quiet, 2 talk, 3 done
unsigned long micTestQuietUntil = 0, micTestTalkUntil = 0;
float micTestQuiet = 0, micTestLoud = 0;
volatile bool micTestReq = false;

inline bool micIs(const char *m) { return strcmp(micMode, m) == 0; }

//--------------------------------//Voice over WiFi
//A second ring, in audio scale rather than meter scale. 4096 samples is 256 ms at 16 kHz: enough
//that a WiFi hiccup does not leave a hole, small enough that it cannot hide a growing delay.
#define MICST_RING 4096
#define MICST_CHUNK 512                //samples a packet: 32 ms, 1 KB, ~31 packets a second. Bigger
                                       //than it strictly needs to be on purpose - fourteen MAX7219s
                                       //share this CPU with AsyncTCP, and that fight has caused
                                       //visible stutter before. Tune it down once delay is measured.
#define MICST_LAG_MAX (MICST_RING * 3 / 4)   //drop rather than let the delay grow past ~192 ms
#define MICST_LAG_KEEP MICST_CHUNK           //where the read pointer lands after a drop
int16_t micStRing[MICST_RING];
volatile uint32_t micStWrite = 0;      //monotonic sample counters, not indices: the difference
uint32_t micStRead = 0;                //between them is the backlog, with no wrap to reason about
uint32_t micStDrops = 0;               //packets' worth thrown away to hold the delay down
uint32_t micStSent = 0;
int32_t micHpX1 = 0, micHpY = 0;       //one-pole high-pass state, kills the SPH0645's DC offset

//--------------------------------//Digital mic (I2S)
i2s_chan_handle_t micRxChan = NULL;
bool micI2SReady = false;
bool micLeftChannel = true;              //SEL unconnected on the board selects the left channel

bool micI2SBegin() {
  if(micRxChan) {                        //starting again: let go of the old channel first
    i2s_channel_disable(micRxChan);
    i2s_del_channel(micRxChan);
    micRxChan = NULL;
  }
  i2s_chan_config_t chanCfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  if(i2s_new_channel(&chanCfg, NULL, &micRxChan) != ESP_OK) return false;
  i2s_std_config_t stdCfg = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(MIC_I2S_RATE),
    //The SPH0645 sends its data left-justified rather than in standard Philips timing, which is why
    //it reads as nonsense with the usual settings. MSB format is that left-justified layout.
    .slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO),
    .gpio_cfg = {
      .mclk = I2S_GPIO_UNUSED,
      .bclk = (gpio_num_t)MIC_BCLK,
      .ws = (gpio_num_t)MIC_LRCL,
      .dout = I2S_GPIO_UNUSED,
      .din = (gpio_num_t)MIC_DOUT,
      .invert_flags = {
        .mclk_inv = false,
        .bclk_inv = false,
        .ws_inv = false,
      },
    },
  };
  stdCfg.slot_cfg.slot_mask = micLeftChannel ? I2S_STD_SLOT_LEFT : I2S_STD_SLOT_RIGHT;
  if(i2s_channel_init_std_mode(micRxChan, &stdCfg) != ESP_OK) return false;
  if(i2s_channel_enable(micRxChan) != ESP_OK) return false;
  logPrint("[I] Digital mic started on BCLK " + String(MIC_BCLK) + ", DOUT " + String(MIC_DOUT) +
           ", LRCL " + String(MIC_LRCL));
  return true;
}

//Pulls whatever samples are waiting into the window. Never waits: the animation must not stall for
//the mic, so a pass with nothing ready simply adds nothing.
//Rave mode's spectrum needs the samples themselves, not just their extremes, and it needs them
//unbroken: an FFT over a block with a hole in it is a spectrum of the hole. So the I2S read drains
//everything the DMA is holding rather than taking 64 and leaving the rest, and a short read that
//times out still keeps what it got instead of throwing it away. Speech gains from both - its
//peak-to-peak now sees every sample in the window instead of a sample of them.
#define RAVE_RING 512
int16_t raveRing[RAVE_RING];
uint16_t raveRingAt = 0;
uint32_t raveClipped = 0;                 //mic samples at the very top of its range: it was distorting

//For the health check. A working mic always hisses a little, so its raw words keep changing even in
//a silent room; a dead or unplugged one sends nothing, or the same word over and over.
uint32_t micGotAt = 0, micVaryAt = 0;
int32_t micLastRaw = 0;

void micCollect() {
  if(micIs("I2S")) {
    if(!micI2SReady) return;
    int32_t buf[64];
    for(int pass = 0; pass < 16; pass++) {         //64 ms of audio at most, well over a loop
      size_t got = 0;
      esp_err_t e = i2s_channel_read(micRxChan, buf, sizeof(buf), &got, 0);
      int n = got / sizeof(int32_t);
      if(n > 0) micGotAt = millis();
      for(int i = 0; i < n; i++) {
        if(buf[i] != micLastRaw) { micLastRaw = buf[i]; micVaryAt = millis(); }
        int v = (int)(buf[i] >> MIC_I2S_SHIFT);
        if(v >= 2040 || v <= -2040) raveClipped++;   //within a hair of the top of 32 bits >> 20
        if(v < micWinMin) micWinMin = v;
        if(v > micWinMax) micWinMax = v;
        raveRing[raveRingAt] = (int16_t)constrain(v, -32768, 32767);
        raveRingAt = (raveRingAt + 1) % RAVE_RING;
        if(micStreamOn) {                //only pay for this while someone is listening
          //y = x - x1 + 0.98*y1, about 50 Hz at 16 kHz. Runs on the full-width sample so the
          //offset is gone before the gain multiplies it.
          int32_t x = (int32_t)(buf[i] >> MIC_STREAM_SHIFT);
          micHpY = x - micHpX1 + ((micHpY * 251) >> 8);
          micHpX1 = x;
          int32_t s = ((micHpY >> 2) * (int32_t)cfg.micStreamGain) / 100;
          micStRing[micStWrite % MICST_RING] = (int16_t)constrain(s, -32768, 32767);
          micStWrite = micStWrite + 1;   //not ++: the counter is volatile, and that is deprecated on one
        }
      }
      if(e != ESP_OK || n < 64) return;              //drained
    }
    return;
  }
  int rawInput = 0;
  micGotAt = millis();
  for(int i = 0; i < 16; i++) {           //analog: loop() comes back thousands of times a second
    adc_oneshot_read(adc_handle, MICpin, &rawInput);
    if(rawInput != micLastRaw) { micLastRaw = rawInput; micVaryAt = millis(); }
    if(rawInput < micWinMin) micWinMin = rawInput;
    if(rawInput > micWinMax) micWinMax = rawInput;
  }
}

//Hands whatever is waiting to the socket, oldest first, and defends the delay. Called from loop()
//rather than the socket's own task: binaryAll() only queues, and everything that touches the
//panels or the animation has to stay on one task - that lesson cost a coredump once already.
//The app's half. Small packets on purpose - 160 samples is 10 ms - because over UDP a packet is
//never waited for, so the only thing a big one buys is delay.
#define MICUDP_CHUNK 160
#define MICUDP_LAG_MAX 1600            //100 ms behind: jump forward, the phone smooths the rest
uint32_t micUdRead = 0;
uint16_t micUdSeq = 0;
uint32_t micUdSent = 0;
uint32_t micUdDrops = 0;
bool micUdWasAlive = false;

void micUdpPump() {
  bool alive = micStreamOn && micUdpAlive();
  if(alive != micUdWasAlive) {
    micUdWasAlive = alive;
    micUdRead = micStWrite;
    if(alive) { micUdSent = micUdDrops = 0; logPrint(F("[I] Voice over WiFi: the app started listening")); }
    else logPrint(F("[I] Voice over WiFi: the app stopped listening"));
  }
  if(!alive) return;
  uint32_t lag = micStWrite - micUdRead;
  if(lag > MICUDP_LAG_MAX) { micUdRead = micStWrite - MICUDP_CHUNK; micUdDrops++; lag = MICUDP_CHUNK; }
  IPAddress ip((uint32_t)micUdpPeerIp);
  uint16_t port = micUdpPeerPort;
  //Packet: 'B' 'V', a little-endian sequence number so the phone can see what went missing, then
  //the samples as little-endian int16. 324 bytes.
  static uint8_t pkt[4 + MICUDP_CHUNK * 2];
  for(int guard = 0; guard < 6 && lag >= MICUDP_CHUNK; guard++) {
    pkt[0] = 'B'; pkt[1] = 'V';
    pkt[2] = micUdSeq & 0xFF; pkt[3] = micUdSeq >> 8;
    int16_t *s = (int16_t *)(pkt + 4);
    for(int k = 0; k < MICUDP_CHUNK; k++) s[k] = micStRing[(micUdRead + k) % MICST_RING];
    micUdp.writeTo(pkt, sizeof(pkt), ip, port);
    micUdRead += MICUDP_CHUNK;
    micUdSeq++;
    micUdSent++;
    lag = micStWrite - micUdRead;
  }
}

void micStreamPump() {
  bool want = (micWs.count() > 0 || micUdpAlive() || phListen) && micI2SReady && micIs("I2S");
  if(want != micStreamOn) {
    micStreamOn = want;
    micStRead = micStWrite;             //start from now, not from 256 ms of stale room noise
    micHpX1 = micHpY = 0;
    if(want) micStDrops = micStSent = 0;
  }
  micUdpPump();
  if(!micStreamOn || micWs.count() == 0) { micStRead = micStWrite; return; }

  uint32_t lag = micStWrite - micStRead;
  if(lag > MICST_LAG_MAX) {             //the socket fell behind: throw the middle away, keep talking
    micStRead = micStWrite - MICST_LAG_KEEP;
    micStDrops++;
    lag = MICST_LAG_KEEP;
  }
  //At most a few packets a pass. A burst here is a burst the display has to wait behind.
  static int16_t out[MICST_CHUNK];
  for(int guard = 0; guard < 3 && lag >= MICST_CHUNK; guard++) {
    if(!micWs.availableForWriteAll()) return;   //queue full: leave it, next pass will catch up
    uint32_t from = micStRead % MICST_RING;
    if(from + MICST_CHUNK <= MICST_RING) {
      memcpy(out, &micStRing[from], MICST_CHUNK * sizeof(int16_t));
    } else {                            //the chunk straddles the end of the ring
      uint32_t first = MICST_RING - from;
      memcpy(out, &micStRing[from], first * sizeof(int16_t));
      memcpy(out + first, micStRing, (MICST_CHUNK - first) * sizeof(int16_t));
    }
    micWs.binaryAll((const char *)out, MICST_CHUNK * sizeof(int16_t));
    micStRead += MICST_CHUNK;
    micStSent++;
    lag = micStWrite - micStRead;
  }
}

void startMicCal() {
  micCalUntil = millis() + 1500;
  micCalFloor = 99999;
  logPrint(F("[I] Listening to the room to find the noise floor"));
}

void startMicLoud() {
  micLoudUntil = millis() + 3000;
  micLoudPeak = 0;
  micLoudClipped = false;
  logPrint(F("[I] Listening to a normal speaking voice to set Range"));
}

void startMicTest() {
  micTestPhase = 1;
  micTestQuietUntil = millis() + 2000;
  micTestTalkUntil = millis() + 5000;
  micTestQuiet = 99999;
  micTestLoud = 0;
  logPrint(F("[I] Mic test: keep quiet"));
}

void finishMicCal() {
  micCalUntil = 0;
  if(micCalFloor > 90000) return;
  micNoise = micCalFloor;
  cfg.spMin = (int)(micNoise + 0.5f);
  cfg.save();
  logPrint("[I] Noise floor measured: " + String(cfg.spMin));
  //A quiet room should swing a few tens of counts out of 4095. Hundreds means the mic board is
  //amplifying its own supply noise, and since loudness is measured above this floor, a voice
  //quieter than the noise can never register. Say so rather than quietly accepting it.
  if(cfg.spMin > 800) {
    micGainHint = 3;
    logPrint("[E] Noise floor is huge (" + String(cfg.spMin) + " of 4095): turn the mic's gain right down");
  } else if(micGainHint == 3) {
    micGainHint = 0;                     //a sane floor: drop the old complaint
  }
}

void finishMicLoud() {
  micLoudUntil = 0;
  float above = micLoudPeak - micNoise;
  if(above < 10) {                       //heard next to nothing over the room itself
    micGainHint = 2;
    logPrint("[E] Heard almost nothing (swing " + String((int)micLoudPeak) + " against a floor of " +
             String((int)micNoise) + "): turn the mic's gain up");
    return;
  }
  //Aim for normal speech to land about 80 of 100, leaving room above for a raised voice
  cfg.spMax = constrain((int)(above * 100.0f / 80.0f + 0.5f), 20, 4000);
  micGainHint = micLoudClipped ? 3 : 1;
  cfg.save();
  logPrint("[I] Range set to " + String(cfg.spMax) + " from a swing of " + String((int)micLoudPeak) +
           (micLoudClipped ? " (clipping: turn the gain down)" : ""));
}

//--------------------------------//getting stored anims names and count
#define MAX_ANIMS 50   //the size of availAnims
//Runs on the web task (/getfiles) while the loop task steps through availAnims for the button, so
//the list is read from disk first and only swapped in under the mutex.
void getFilesFunc() {
  String names[MAX_ANIMS];
  String cache = "";
  uint8_t count = 0;
  File root = LittleFS.open("/anims");
  File file = root.openNextFile();
  while(file) {
    String name = String(file.name());
    if(count < MAX_ANIMS && !file.isDirectory() && name.endsWith(".json")) {
      names[count++] = name;
      cache += name + ";";
    }
    file = root.openNextFile();
  }
  if(count == MAX_ANIMS) logPrint("[E] More than " + String(MAX_ANIMS) + " faces: only the first " + String(MAX_ANIMS) + " are listed");
  xSemaphoreTake(animQueueMutex, portMAX_DELAY);
  for(int i = 0; i < MAX_ANIMS; i++) availAnims[i] = names[i];
  totalAnims = count;
  getfilesCache = cache;
  getfilesProper = false;
  xSemaphoreGive(animQueueMutex);
}

//--------------------------------//Structs for anims in psram
struct FramesEars {
  int timespan;
  long ledColor[earLedsNum];
};

struct AnimNowEars {
  int type;
  int numOfFrames;
  FramesEars* frames = nullptr;
};

struct FramesVisor {
  int timespan;
  uint64_t leds[MATRIXESNUM];
  long ledsBlush[blushLedsNum];
  long fColor[MATRIXESNUM];
  long ppColor[MATRIXESNUM][64];
};

struct AnimNowVisor {
  int type;
  int numOfFrames;
  FramesVisor* frames = nullptr;
  bool isMouth[MATRIXESNUM];
  bool canBlink = false;      //the face says the mask may blink it (set in the face designer)
  bool saysBlink = false;     //whether the face said anything at all; if not, fall back to the timings
};

AnimNowEars* earsNow;
AnimNowVisor* visorNow;

//--------------------------------//MAX LEDs
#include <MD_MAX72xx.h>
#include <SPI.h>

MD_MAX72XX mx = MD_MAX72XX(HARDWARE_TYPE, MAX_MOSI, MAX_CLK, MAX_CS, MATRIXESNUM);

//--------------------------------//WS2812 LEDs
CRGB earLeds[earLedsNum];
CRGB blushLeds[blushLedsNum];
CRGB visorLeds[MATRIXESNUM*64];
CRGB visorLedsNEW[MATRIXESNUM*64];
CRGB c2Leds[earLedsNum+blushLedsNum];

CLEDController *ledController[2];

// ---------------------------------------------------------------- cheek strip (WS2812B, GPIO 8)
// One chain: in at the back of the left side as worn, forward to the snout tip, across, then back
// along the right. Only the left side is fitted so far. This is a bench test - nothing is saved and
// the page has no controls for it yet, so drive it from /strip.
#define STRIP_MAX 64                 //registered once at this size, so the count can change without a reflash
CRGB stripLeds[STRIP_MAX];
//Every pin nothing else is using. All of them carry the same waveform until the wire is traced.
const uint8_t STRIP_PINS[] = {7, 8, 11, 15, 16, 17, 18};
uint8_t stripPin = 18;               //the pad the wire is really on; 8 was the guess, 18 was right
uint32_t stripMask = 0;              //which pins to drive, normally just the one
uint8_t stripBytes[STRIP_MAX * 3];   //the frame, already scaled: the timed loop touches only DRAM
#define STRIP_FASTLED_PIN 18         //FastLED needs the pin at compile time; this is the traced one
CLEDController *stripCtl = nullptr;  //the RMT path, when the chosen pin is the one above
uint8_t stripDrv = 0;                //0 FastLED/RMT, 1 hand-timed. FastLED wins: on the bench the
                                     //hardware-timed waveform was visibly steadier than counting cycles.
bool stripReady = false;             //the pins have been set to outputs
uint8_t stripTest = 0;               //0 the real thing, 1 rainbow, 2 dot, 3 red, 4 pin high, 5 ends
uint32_t stripLastFrame = 0;
uint32_t stripBoopAt = 0;            //when the last boop landed, for the flare and the hold
bool stripBoopHeld = false;          //the paw is still there, so the blush stays up
float stripPeak = 0;                 //the meter's peak mark, falling back a little each frame
float stripProxLvl = 0;              //the glow as drawn: eased towards the reading, never snapped to it
//The glow's own resting level. It cannot use boopFloor: that one is deliberately pulled down fast
//and let up slowly, because the boop wants the lowest recent reading to measure a jab against. It
//therefore sits at the BOTTOM of the noise, and anything measured from it carries a standing
//positive bias - which is why the cheeks sat dimly lit with nothing near the snout. A slow
//symmetric average sits in the middle of the noise instead, so the signal is really zero at rest.
float stripProxBase = -1;
#define STRIP_PROX_FLOOR 4.0f        //counts of wobble to ignore around that baseline
#define STRIP_PROX_EASE 0.004f       //how fast the baseline follows; ~8 s, so a paw cannot outrun it
int16_t stripIdAt = -1;              //one LED lit white, so tapping the diagram shows which is which
uint32_t stripIdUntil = 0;
CRGB stripSent[STRIP_MAX];           //what actually went out last time
uint8_t stripSentBri = 255;
bool stripSentOnce = false;

CRGB pixelBuffer[18];
CRGB visorPixelBuffer[10];
uint8_t noiseData[earLedsNum];

DEFINE_GRADIENT_PALETTE( blackWhite_gp ) {
  0,   100,  0, 0,
  120,   0,  0, 0,
  255, 255,  255, 255
};
CRGBPalette16 blackWhite = blackWhite_gp;

const std::vector<std::vector<int>> lookupDiag1 = 
{{14,15,16},
 {13,27,28,1},
 {12,26,36,17,2},
 {25,35,29,18},
 {11,34,37,30,3},
 {24,33,31,19},
 {10,23,32,20,4},
 {9,22,21,5},
 {8,7,6}};

const std::vector<std::vector<int>> lookupDiag2 = 
{{2,3,4},
 {1,18,19,5},
 {16,17,30,20,6},
 {28,29,31,21},
 {15,36,37,32,7},
 {27,35,33,22},
 {14,26,34,23,8},
 {13,25,24,9},
 {12,11,10}};

//--------------------------------//Load functions
bool loadAnim(String anim, String temp) {
  JsonDocument doc;
  DeserializationError error;

  if (currentAnim != anim || anim == "POSTAnimLoad") {
    if(anim == "POSTAnimLoad") {
      logPrint(F("[I] POST load"));
      error = deserializeJson(doc, temp);
    } else {
      delay(25);
      File file = LittleFS.open("/anims/"+anim, "r");
      if (!file) {
        logPrint(F("[E] There was an error opening the animation file!"));
        file.close();
        if(anim.endsWith(".json")) healthAlert(F("PROBLEM"), F("FACE MISSING"), anim.substring(0, 21), "Face " + anim + " is missing");
        return false;
      }
      logPrint(F("[I] Animation file opened!"));
      ReadBufferingStream bufferedFile{file, 64};
      error = deserializeJson(doc, bufferedFile);
      file.close();
    }
    
    if(error){
      logPrint("[E] Failed to deserialize animation file! : " + String(error.c_str()));
      if(anim.endsWith(".json"))
        healthAlert(F("PROBLEM"), F("FACE DAMAGED"), anim.substring(0, 21), "Face " + anim + " is damaged and would not load");
      return false;
    }

    // Free previously allocated frames
    if (earsNow->frames) { free(earsNow->frames); earsNow->frames = nullptr; }
    if (visorNow->frames) { free(visorNow->frames); visorNow->frames = nullptr; }

    xSemaphoreTake(animQueueMutex, portMAX_DELAY);
    currentAnim = anim;
    xSemaphoreGive(animQueueMutex);

    //Ears anim type
    for(int o=0;o<earTypeSize;o++) {
      if(doc["ears"]["type"].as<String>() == earTypes[o]) {
        earsNow->type = o;
        break;
      }
    }
    //Ears anim load. calloc, not malloc: a frame that lists fewer LEDs than there are would
    //otherwise show whatever the memory held before.
    earsNow->numOfFrames = doc["ears"]["frames"].size();
    earsNow->frames = earsNow->numOfFrames ? (FramesEars*) ps_calloc(earsNow->numOfFrames, sizeof(FramesEars)) : nullptr;
    if(earsNow->numOfFrames && !earsNow->frames) earsNow->numOfFrames = 0;
    for(int x = 0; x < earsNow->numOfFrames; x++) {
      earsNow->frames[x].timespan = doc["ears"]["frames"][x]["timespan"].as<int>();
      for(int y = 0; y < (int)doc["ears"]["frames"][x]["leds"].size() && y < earLedsNum; y++) {
        earsNow->frames[x].ledColor[y] = strtol(doc["ears"]["frames"][x]["leds"][y].as<String>().c_str(), NULL, 16);
      }
    }
    //Visor anim type
    for(int o=0;o<visTypeSize;o++) {
      if(doc["visor"]["type"].as<String>() == visorTypes[o]) {
        visorNow->type = o;
        break;
      }
    }
    //One-shot animations (e.g. scrolling text set to play once) name the face to go back to
    visorThen = doc["visor"]["then"] | "";
    //Text sent mid-boop or mid-lean names the boop or tilt face as the one to go back to, since
    //that is what was showing. Going back there would leave it up for good: go to the picked face.
    if((booping || wasTilt) && visorThen != "" &&
       (visorThen == cfg.aBoop || visorThen == cfg.aSass || visorThen == cfg.aMilestone ||
        visorThen == cfg.aTilt || visorThen == cfg.aTilt2))
      visorThen = baseFace();
    //isMouth
    //Everything below is indexed by panel, so a face drawn for a bigger mask is cut to this one
    //rather than allowed to write past the end of the arrays.
    for(int y = 0; y < MATRIXESNUM; y++) {
      visorNow->isMouth[y] = y < (int)doc["visor"]["isMouth"].size() && doc["visor"]["isMouth"][y].as<bool>();
    }
    //canBlink: the face designer's "The mask may blink this face". Faces drawn before this existed
    //say nothing, and those fall back to judging by the frame timings.
    visorNow->saysBlink = !doc["visor"]["canBlink"].isNull();
    visorNow->canBlink = doc["visor"]["canBlink"] | false;
    //Visor anim load
    //At least one frame: the renderer reads frames[0] whatever the file said. Zeroed, so panels
    //and colours a frame leaves out come out dark rather than as leftover memory.
    visorNow->numOfFrames = doc["visor"]["frames"].size();
    int visorAlloc = visorNow->numOfFrames > 0 ? visorNow->numOfFrames : 1;
    visorNow->frames = (FramesVisor*) ps_calloc(visorAlloc, sizeof(FramesVisor));
    if(!visorNow->frames) {
      logPrint(F("[E] Not enough PSRAM for that animation"));
      visorNow->numOfFrames = 0;
      xSemaphoreTake(animQueueMutex, portMAX_DELAY);
      currentAnim = "";
      xSemaphoreGive(animQueueMutex);
      return false;
    }
    if(visorNow->numOfFrames == 0) {
      visorNow->numOfFrames = 1;
      visorNow->frames[0].timespan = 1000;
    }
    for(int x = 0; x < (int)doc["visor"]["frames"].size(); x++) {
      visorNow->frames[x].timespan = doc["visor"]["frames"][x]["timespan"].as<int>();
      numAnimBlush = (uint8_t)doc["visor"]["frames"][x]["ledsBlush"].size();
      for(int y = 0; y < numAnimBlush; y++) {
        if(y<blushLedsNum) {
          visorNow->frames[x].ledsBlush[y] = strtol(doc["visor"]["frames"][x]["ledsBlush"][y].as<String>().c_str(), NULL, 16);
        }
      }
      numOfSegm = min((int)doc["visor"]["frames"][x]["leds"].size(), MATRIXESNUM);
      for(int y = 0; y < numOfSegm; y++) {
        visorNow->frames[x].fColor[y] = strtol(doc["visor"]["frames"][x]["fColor"][y].as<String>().c_str(), NULL, 16); //should return 0 if not present
        visorNow->frames[x].leds[y] = strtoull(doc["visor"]["frames"][x]["leds"][y].as<String>().c_str(), NULL, 16); //string to uint64
      }
      //ppColor is already zero from calloc
      int numOfpp = doc["visor"]["frames"][x]["ppColor"].size();
      for(int y = 0; y < numOfpp; y++) {
        JsonVariant pp = doc["visor"]["frames"][x]["ppColor"][y];
        int m = pp["mIndex"].as<int>();
        if(m < 0 || m >= MATRIXESNUM) continue;
        int numOfppData = pp["data"].size();
        for(int z = 0; z < numOfppData; z++) { //ppColor[matrix][pixel] = color
          int px = pp["data"][z][0].as<int>();
          if(px < 0 || px >= 64) continue;
          visorNow->frames[x].ppColor[m][px] = strtol(pp["data"][z][1].as<String>().c_str(), NULL, 16);
        }
      }
    }

    instantReload = true;
    currentVisorFrame = 0;
    currentEarsFrame = 0;

    if(oledLegacy()) {
      oled.writeAnim(anim.substring(0,anim.length()-5));
      oled.writeRGB(vTAcro[visorNow->type]);
    }
    return true;
  }
  return false;
}

//--------------------------------//BLE
#define CONFIG_BT_NIMBLE_MAX_CONNECTIONS 2
#define CONFIG_BT_NIMBLE_ROLE_CENTRAL_DISABLED
#define CONFIG_BT_NIMBLE_ROLE_OBSERVER_DISABLED
#define CONFIG_BT_NIMBLE_MEM_ALLOC_MODE_EXTERNAL 1
#include "NimBLEDevice.h"

BLEServer *pServer = NULL;
BLECharacteristic * pCharacteristic;
BLEAdvertising* pAdvertising;

//Commands a phone can send, beyond the four the physical remote uses. Everything here runs on the
//NimBLE stack task, not the loop task, so nothing touches the panels, the filesystem or the config
//directly: it sets the same request flags the web endpoints set and lets loop() do the work.
//Defined below this point in the file, so they need saying up front.
void showPhrase(int slot);
void doButtonAction(const String &action, const String &face, int phraseSlot);
void rmtSendInfo();
volatile bool bleSaveReq = false;     //config changed over BLE: save it from the loop task
volatile int8_t bleDisplayReq = 0;    //1 = displays on, -1 = off
volatile int8_t blePhraseReq = -1;    //quick phrase slot to play
volatile int8_t bleScreenReq = 0;     //1 = step the status screen on a page

//What the mask is doing now, as one short line a phone can parse: each field is key=value.
//Deliberately small enough to fit a single BLE notification at the negotiated MTU.
static String bleStatusLine() {
  String s = "s";
  s += " face=" + (currentAnim.endsWith(".json") ? currentAnim.substring(0, currentAnim.length() - 5) : currentAnim);
  s += " bright=" + String(visorBright());
  s += " boops=" + String(cfg.boopCount);
  s += " sleep=" + String(sleeping ? 1 : 0);
  s += " disp=" + String(displayOn ? 1 : 0);
  s += " speech=" + String(cfg.speechEna ? 1 : 0);
  return s;
}

class MyCallbacks: public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* pCharacteristic, NimBLEConnInfo& connInfo) override {
      String temp = String(pCharacteristic->getValue().c_str());
      //--- commands a phone app sends: one letter, a colon, then the value ---
      if(temp.length() > 1 && temp.charAt(1) == ':') {
        String val = temp.substring(2);
        switch(temp.charAt(0)) {
          case 's':                                  //s: ask what the mask is doing
            pCharacteristic->setValue(bleStatusLine().c_str());
            pCharacteristic->notify();
            logPrint(F("[I] BT: status"));
            return;
          case 'b': {                                //b:0-15 panel brightness
            int v = constrain(val.toInt(), 0, 15);
            cfg.bVisor = v;
            brightnessDirty = true;
            bleSaveReq = true;
            logPrint("[I] BT: brightness " + String(v));
            return;
          }
          case 'd':                                  //d:0 / d:1 displays off or on
            bleDisplayReq = val.toInt() ? 1 : -1;
            logPrint("[I] BT: displays " + String(val.toInt() ? "on" : "off"));
            return;
          case 'z':                                  //z:0 / z:1 wake or sleep
            sleepRequest = val.toInt() ? 1 : -1;
            logPrint("[I] BT: " + String(val.toInt() ? "sleep" : "wake"));
            return;
          case 'p':                                  //p:0-5 play a quick phrase
            blePhraseReq = (int8_t)constrain(val.toInt(), 0, 5);
            logPrint("[I] BT: phrase " + String(blePhraseReq));
            return;
          case 'n':                                  //n:1 step the status screen on
            bleScreenReq = 1;
            logPrint(F("[I] BT: next screen page"));
            return;
          case 'w':                                  //w:1 play the wake-up warm-up
            wakeFlickReq = true;
            logPrint(F("[I] BT: warm-up"));
            return;
          case 'm':                                  //m:0 / m:1 speech on or off
            cfg.speechEna = val.toInt() != 0;
            bleSaveReq = true;
            logPrint("[I] BT: speech " + String(cfg.speechEna ? "on" : "off"));
            return;
          case 'f': {                                //f:name pick a face by name
            for(int i = 0; i < totalAnims; i++) {
              if(val == availAnims[i].substring(0, availAnims[i].length() - 5)) {
                xSemaphoreTake(animQueueMutex, portMAX_DELAY);
                animToLoad = availAnims[i];
                xSemaphoreGive(animQueueMutex);
                break;
              }
            }
            logPrint("[I] BT: face " + val);
            return;
          }
        }
      }
      if(temp.charAt(0) == 'g') { //legacy remote reasons
        pCharacteristic->setValue("i"+String(totalAnims));
        pCharacteristic->notify();
      } else if (temp.charAt(0) == '?') {
        String animtemp;
        for(int i = 0; i < totalAnims; i++) {
          animtemp += availAnims[i].substring(0, availAnims[i].length() - 5);
          animtemp += ";";
        }
        pCharacteristic->setValue(animtemp);
        pCharacteristic->notify(true);
      } else if (temp.charAt(0) == ';') { //command
        if (temp.indexOf("rgb") > 0 && visorType == "WS2812") {
          visorNow->type++;
          if(visorNow->type == visTypeSize)
            visorNow->type = 0;
          if(oledLegacy())
            oled.writeRGB(vTAcro[visorNow->type]);
        } else if (temp.indexOf("set") > 0) {
          temp.remove(0,4);
          if(oledLegacy())
            oled.writeSet(temp.toInt()+1);
        }
      } else if (temp.toInt() > 0 && temp.toInt() <= totalAnims){ //legacy remote reasons
        xSemaphoreTake(animQueueMutex, portMAX_DELAY);
        animToLoad = availAnims[temp.toInt()-1];
        xSemaphoreGive(animQueueMutex);
      } else {
        for(int i = 0; i < totalAnims; i++) {
          if(temp == availAnims[i].substring(0, availAnims[i].length() - 5)) {
            xSemaphoreTake(animQueueMutex, portMAX_DELAY);
            animToLoad = availAnims[i];
            xSemaphoreGive(animQueueMutex);
          }
        }
      }
      logPrint("[I] BT Recv.: "+temp);
    };
} chrCallbacks;

//--------------------------------//Phone alerts: the wearer's own phone, over Bluetooth
//A phone that is not on the mask's WiFi - the one with the SIM in it - sends its calls and texts
//here, and the button answers them. The link is the opposite of the open ffe0 one above: every
//characteristic needs an encrypted connection, pairing needs a code that only appears on the
//inside screen, and nothing is ever sent to any connection but the paired phone's. Someone nearby
//can see the mask advertising, but cannot pair without being inside it, and cannot read a thing.
//
//Everything that arrives runs on the NimBLE task, so it is only queued here; phoneStep() in loop()
//does the work. Fields are split by the ASCII unit separator, which no message text contains.
#define PHONE_SVC   "8b0e0001-7a1d-4c55-9e6b-5b1d0b17e0a1"
#define PHONE_RX    "8b0e0002-7a1d-4c55-9e6b-5b1d0b17e0a1"   //phone -> mask, the events
#define PHONE_TX    "8b0e0003-7a1d-4c55-9e6b-5b1d0b17e0a1"   //mask -> phone, the button and health
#define PHONE_AUDIO "8b0e0004-7a1d-4c55-9e6b-5b1d0b17e0a1"   //mask -> phone, the mic while you dictate
#define PHONE_SEP '\x1f'
NimBLECharacteristic *phoneTx = nullptr, *phoneAudio = nullptr;
volatile uint16_t phoneConn = BLE_HS_CONN_HANDLE_NONE;  //the paired phone's connection, once encrypted
volatile uint32_t phonePin = 0, phonePinAt = 0;          //the code to show while a phone pairs
volatile bool phoneLinkedReq = false, phoneGoneReq = false;
SemaphoreHandle_t phoneMutex = NULL;
#define PHONE_INQ 8
String phoneInQ[PHONE_INQ];
uint8_t phoneInHead = 0, phoneInCount = 0;

class PhoneRxCallbacks : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& connInfo) override {
    if(!connInfo.isEncrypted()) return;  //the flags already insist on it; belt and braces
    if(phoneConn != connInfo.getConnHandle()) { phoneConn = connInfo.getConnHandle(); phoneLinkedReq = true; }
    String v = String(c->getValue().c_str());
    xSemaphoreTake(phoneMutex, portMAX_DELAY);
    if(phoneInCount == PHONE_INQ) { phoneInHead = (phoneInHead + 1) % PHONE_INQ; phoneInCount--; } //drop the oldest
    phoneInQ[(phoneInHead + phoneInCount) % PHONE_INQ] = v;
    phoneInCount++;
    xSemaphoreGive(phoneMutex);
  }
} phoneRxCallbacks;

class ServerCallbacks : public NimBLEServerCallbacks {
  void onDisconnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo, int reason) override {
      if(connInfo.getConnHandle() == phoneConn) { phoneConn = BLE_HS_CONN_HANDLE_NONE; phoneGoneReq = true; }
      NimBLEDevice::startAdvertising();
  }
  uint32_t onPassKeyDisplay() override {    //a phone is pairing: make a code and put it on the screen
    uint32_t pin = esp_random() % 1000000;
    phonePin = pin;
    phonePinAt = millis();
    return pin;
  }
  void onAuthenticationComplete(NimBLEConnInfo& connInfo) override {
    phonePin = 0;
    if(!connInfo.isEncrypted()) return;     //wrong code or cancelled: it simply gets nothing
    phoneConn = connInfo.getConnHandle();
    phoneLinkedReq = true;
    //15-30 ms between exchanges: dictation needs about sixteen packets a second
    pServer->updateConnParams(connInfo.getConnHandle(), 12, 24, 0, 400);
  }
} serverCallbacks;

bool startBLE() {
  std::string stdStr(cfg.wifiName.c_str(), cfg.wifiName.length());
  BLEDevice::init(stdStr);
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);
  //The default 23-byte MTU leaves 20 usable bytes, which silently truncates the face list and the
  //status line. Ask for the most a phone will give us; a device that refuses just keeps the default.
  NimBLEDevice::setMTU(517);
  //Pairing: bonded, protected against a man in the middle, LE Secure Connections. The mask can
  //only show a code, so the phone is the one that types it in.
  NimBLEDevice::setSecurityAuth(true, true, true);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);

  pServer = BLEDevice::createServer();
  pServer->setCallbacks(&serverCallbacks);
  pAdvertising = NimBLEDevice::getAdvertising();
  pAdvertising->setName(stdStr);

  if(cfg.phoneEna) {
    if(!phoneMutex) phoneMutex = xSemaphoreCreateMutex();
    NimBLEService *ps = pServer->createService(PHONE_SVC);
    NimBLECharacteristic *rx = ps->createCharacteristic(PHONE_RX,
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_ENC | NIMBLE_PROPERTY::WRITE_AUTHEN);
    rx->setCallbacks(&phoneRxCallbacks);
    phoneTx = ps->createCharacteristic(PHONE_TX,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC | NIMBLE_PROPERTY::READ_AUTHEN | NIMBLE_PROPERTY::NOTIFY);
    phoneAudio = ps->createCharacteristic(PHONE_AUDIO,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC | NIMBLE_PROPERTY::READ_AUTHEN | NIMBLE_PROPERTY::NOTIFY);
    ps->start();
    pAdvertising->addServiceUUID(NimBLEUUID(PHONE_SVC));
  }
  if(!cfg.bleEna) {                        //phone alerts only: no open service at all
    pAdvertising->enableScanResponse(true);
    return pAdvertising->start(0);
  }

  BLEService *pService = pServer->createService("ffe0");

  pCharacteristic = pService->createCharacteristic("ffe1",
      NIMBLE_PROPERTY::BROADCAST | NIMBLE_PROPERTY::READ  |
      NIMBLE_PROPERTY::NOTIFY    | NIMBLE_PROPERTY::WRITE |
      NIMBLE_PROPERTY::INDICATE
  );
  pCharacteristic->setValue(totalAnims);
  pCharacteristic->setCallbacks(&chrCallbacks);

  pAdvertising->addServiceUUID(BLEUUID(pService->getUUID()));
  pAdvertising->enableScanResponse(true);
  if(!pAdvertising->start(0)) {
    return false;
  }
  return true;
}

//--------------------------------//Over-the-air updates
//Replaces ElegantOTA. One upload endpoint takes either image and works out which it is from the
//bytes, not the file name: an app image starts with 0xE9, a LittleFS image has "littlefs" at
//offset 8. Anything else is refused before a byte is written.
//
//Firmware goes to whichever app slot isn't running, and only becomes the boot slot once the
//whole image has arrived and checked out. It then boots on probation: if it resets before it has
//run for 30 s, the bootloader puts the previous firmware back on its own.
//
//The filesystem can't work that way - there is only one live copy, and the page doing the
//upload is served from it. So it is written to the fsstage partition, read back and checked,
//and only copied over the live filesystem at the next boot, before anything mounts it. Settings
//live inside that filesystem, so they are lifted out first and put back afterwards. If power
//goes during the copy, the next boot simply starts it again.
//
//Costs nothing while idle: the endpoints only do work during an upload, and loop() just checks
//two numbers.

//The core confirms any new firmware as good during start-up, before setup() runs, which would
//make rollback protect against almost nothing. Deferring it lets loop() confirm it instead,
//once it has actually run.
extern "C" bool verifyRollbackLater() { return true; }

enum OtaKind { OTA_NONE, OTA_APP, OTA_FS };
OtaKind otaKind = OTA_NONE;
String otaError = "";
size_t otaBytes = 0;                       //filesystem bytes committed to the staging area so far
const esp_partition_t *otaStage = nullptr;
MD5Builder otaMd5;
static uint8_t otaBlock[4096];             //staging is written a sector at a time
static uint8_t otaCheckBuf[4096];
size_t otaBlockFill = 0;
volatile unsigned long otaRebootAt = 0;    //set once an upload is accepted; loop() restarts
bool otaConfirmed = false;

bool otaFlushBlock() { //erase one sector, then write it, so the erase is spread over the upload
  if(otaBlockFill == 0) return true;
  if(otaBytes + otaBlockFill > otaStage->size) { otaError = "The filesystem image is bigger than the partition"; return false; }
  if(esp_partition_erase_range(otaStage, otaBytes, sizeof(otaBlock)) != ESP_OK ||
     esp_partition_write(otaStage, otaBytes, otaBlock, otaBlockFill) != ESP_OK) {
    otaError = "Writing the staging area failed";
    return false;
  }
  otaBytes += otaBlockFill;
  otaBlockFill = 0;
  return true;
}

//--------------------------------//Web pages from the app
//Only the page files themselves: a name with no folders and one of these endings. config.json,
//screen.json and the faces in /anims can't be reached this way, so an update never loses them.
String webFileError = "";
bool webFileOk = false;
File webFile;
String webFileName = "";

bool webNameOk(const String &n) {
  if(n.length() == 0 || n.length() > 40 || n[0] == '.') return false;
  for(size_t i = 0; i < n.length(); i++) {
    char c = n[i];
    if(!(isalnum(c) || c == '.' || c == '-' || c == '_')) return false;
  }
  if(n == "manifest.json") return true;
  const char *ends[] = {".html", ".js", ".js.gz", ".css", ".png", ".svg", ".ico"};
  for(const char *e : ends) if(n.endsWith(e)) return true;
  return false;
}

void webFileUpload(AsyncWebServerRequest *request, String filename, size_t index, uint8_t *data, size_t len, bool final) {
  if(index == 0) {
    webFileError = ""; webFileOk = false;
    webFileName = filename;
    if(!webNameOk(filename)) { webFileError = "Not a web page file: " + filename; return; }
    webFile = LittleFS.open("/" + filename + ".part", "w");   //the old copy stays until this one is whole
    if(!webFile) { webFileError = "Couldn't open " + filename + " for writing"; return; }
  }
  if(webFileError != "" || filename != webFileName) return;
  if(len && webFile.write(data, len) != len) {
    webFileError = "The mask's storage is full";
    webFile.close();
    LittleFS.remove("/" + filename + ".part");
    return;
  }
  if(final) {
    webFile.close();
    LittleFS.remove("/" + filename);
    if(!LittleFS.rename("/" + filename + ".part", "/" + filename)) { webFileError = "Couldn't put " + filename + " in place"; return; }
    webFileOk = true;
  }
}

void otaUpload(AsyncWebServerRequest *request, String filename, size_t index, uint8_t *data, size_t len, bool final) {
  if(index == 0) {
    otaKind = OTA_NONE; otaError = ""; otaBytes = 0; otaBlockFill = 0;
    if(len >= 1 && data[0] == 0xE9) otaKind = OTA_APP;
    else if(len >= 16 && memcmp(data + 8, "littlefs", 8) == 0) otaKind = OTA_FS;
    else otaError = "That isn't a firmware or filesystem image";

    if(otaKind == OTA_APP && !Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) {
      otaError = String("Couldn't start the update: ") + Update.errorString();
      otaKind = OTA_NONE;
    } else if(otaKind == OTA_FS) {
      otaStage = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "fsstage");
      if(!otaStage) {
        otaError = "No staging area - the new partition table has to be flashed over USB once first";
        otaKind = OTA_NONE;
      } else {
        otaMd5.begin();
      }
    }
    logPrint(otaKind == OTA_APP ? F("[I] Update: receiving firmware")
           : otaKind == OTA_FS  ? F("[I] Update: receiving filesystem") : F("[E] Update: file refused"));
  }

  if(otaError == "") {
    if(otaKind == OTA_APP) {
      if(Update.write(data, len) != len) otaError = String("Writing firmware failed: ") + Update.errorString();
    } else if(otaKind == OTA_FS) {
      otaMd5.add(data, len);
      size_t off = 0;
      while(off < len && otaError == "") {
        size_t room = sizeof(otaBlock) - otaBlockFill;
        size_t take = (len - off < room) ? (len - off) : room;
        memcpy(otaBlock + otaBlockFill, data + off, take);
        otaBlockFill += take;
        off += take;
        if(otaBlockFill == sizeof(otaBlock)) otaFlushBlock();
      }
    }
  }

  if(!final) return;
  if(otaKind == OTA_APP) {
    if(otaError != "") Update.abort();
    else if(!Update.end(true)) otaError = String("The firmware didn't check out: ") + Update.errorString();
  } else if(otaKind == OTA_FS && otaError == "" && otaFlushBlock()) {
    otaMd5.calculate();
    String want = otaMd5.toString();
    const esp_partition_t *live = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, "spiffs");
    if(!live || otaBytes != live->size) {
      otaError = "The filesystem image isn't the size of the filesystem partition";
    } else {
      MD5Builder check;                       //read back what landed rather than trust the write
      check.begin();
      for(size_t pos = 0; pos < otaBytes && otaError == ""; pos += sizeof(otaCheckBuf)) {
        size_t n = (otaBytes - pos < sizeof(otaCheckBuf)) ? (otaBytes - pos) : sizeof(otaCheckBuf);
        if(esp_partition_read(otaStage, pos, otaCheckBuf, n) != ESP_OK) otaError = "Reading the staging area back failed";
        else check.add(otaCheckBuf, n);
      }
      check.calculate();
      if(otaError == "" && check.toString() != want) otaError = "The staged filesystem didn't read back correctly";
    }
    if(otaError == "") {
      Preferences pref;
      pref.begin("ota", false);
      pref.putUInt("fsLen", otaBytes);
      pref.putString("fsMd5", want);
      pref.putUChar("fsTries", 0);
      pref.putBool("fsPending", true);        //set last, so a half-written record is never acted on
      pref.end();
    }
  }
}

void applyStagedFilesystem() { //setup(), before LittleFS mounts: a staged filesystem goes live here
  Preferences pref;
  if(!pref.begin("ota", false)) return;
  if(!pref.getBool("fsPending", false)) { pref.end(); return; }

  const esp_partition_t *stage = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "fsstage");
  const esp_partition_t *live  = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, "spiffs");
  size_t len = pref.getUInt("fsLen", 0);
  String want = pref.getString("fsMd5", "");
  uint8_t tries = pref.getUChar("fsTries", 0);
  if(!stage || !live || len != live->size || want == "" || tries >= 3) {
    Serial.println(F("[E] Staged filesystem abandoned"));
    pref.putBool("fsPending", false);
    pref.end();
    return;
  }
  pref.putUChar("fsTries", tries + 1);

  //Settings are inside the filesystem about to be replaced. Lift them out on the first attempt
  //and hold them in NVS, so an interrupted copy can't lose them.
  if(!pref.getBool("cfgHeld", false)) {
    if(LittleFS.begin(false)) {
      File f = LittleFS.open("/config.json", "r");
      if(f) { pref.putString("cfgJson", f.readString()); f.close(); }
      f = LittleFS.open("/configCRC.txt", "r");
      if(f) { pref.putString("cfgCrc", f.readString()); f.close(); }
      LittleFS.end();
    }
    pref.putBool("cfgHeld", true);
  }

  Serial.println(F("[I] Applying the staged filesystem..."));
  bool ok = esp_partition_erase_range(live, 0, live->size) == ESP_OK;
  for(size_t pos = 0; ok && pos < len; pos += sizeof(otaCheckBuf)) {
    size_t n = (len - pos < sizeof(otaCheckBuf)) ? (len - pos) : sizeof(otaCheckBuf);
    ok = esp_partition_read(stage, pos, otaCheckBuf, n) == ESP_OK &&
         esp_partition_write(live, pos, otaCheckBuf, n) == ESP_OK;
  }
  MD5Builder check;
  check.begin();
  for(size_t pos = 0; ok && pos < len; pos += sizeof(otaCheckBuf)) {
    size_t n = (len - pos < sizeof(otaCheckBuf)) ? (len - pos) : sizeof(otaCheckBuf);
    ok = esp_partition_read(live, pos, otaCheckBuf, n) == ESP_OK;
    if(ok) check.add(otaCheckBuf, n);
  }
  check.calculate();
  if(!ok || check.toString() != want) {
    //Leave it pending: the staging copy is still good, so start over rather than let
    //LittleFS.begin(true) format a half-copied filesystem.
    Serial.println(F("[E] Filesystem copy didn't verify, trying again"));
    pref.end();
    delay(200);
    ESP.restart();
  }

  if(pref.getBool("cfgHeld", false) && LittleFS.begin(false)) {
    if(pref.isKey("cfgJson")) {
      File f = LittleFS.open("/config.json", "w");
      if(f) { f.print(pref.getString("cfgJson", "")); f.close(); }
    }
    if(pref.isKey("cfgCrc")) {
      File f = LittleFS.open("/configCRC.txt", "w");
      if(f) { f.print(pref.getString("cfgCrc", "")); f.close(); }
    }
    LittleFS.end();
  }
  pref.remove("cfgJson");
  pref.remove("cfgCrc");
  pref.putBool("cfgHeld", false);
  pref.putUChar("fsTries", 0);
  pref.putBool("fsPending", false);          //cleared last: settings are back before this is forgotten
  pref.end();
  Serial.println(F("[I] Staged filesystem applied, settings kept"));
}

//--------------------------------//Joining an existing network
//As well as making its own access point, the mask can join a network you already have: a phone's
//hotspot, or the house WiFi. That is the whole difference between reaching the mask and having
//internet at the same time, because on the mask's own access point a phone cannot have both.
//The access point keeps running throughout, so nothing set here can lock you out of the mask.
//One radio means one channel: while the mask is on someone else's network its own access point
//moves to that network's channel, and anything already connected to it has to join again. That is
//the hardware being a single radio, not a fault.
bool staJoined = false;             //on the network right now
volatile bool staApplyReq = false;  //the details changed on the web page: start over
unsigned long staTryAt = 0;         //when this attempt started; 0 when not trying
bool mdnsUp = false;

void staBegin() {
  WiFi.mode(WIFI_AP_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(cfg.staName.c_str(), cfg.staPass.c_str());
  staTryAt = millis();
  logPrint("[I] Joining " + cfg.staName);
}

void staStop() {
  if(mdnsUp) { MDNS.end(); mdnsUp = false; }
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP);               //the mask's own access point carries on
  staJoined = false;
  staTryAt = 0;
}

//Non-blocking: boot is never held up waiting for a network, and a wrong password just keeps
//retrying slowly in the background instead of stalling the mask.
void staStep() {
  if(staApplyReq) {
    staApplyReq = false;
    staStop();
    if(cfg.staEna && cfg.staName.length()) staBegin();
    else logPrint(F("[I] Not joining a network"));
    return;
  }
  if(!cfg.staEna) return;
  bool up = (WiFi.status() == WL_CONNECTED);
  if(up != staJoined) {
    staJoined = up;
    if(up) {
      staTryAt = 0;
      logPrint("[I] Joined " + cfg.staName + " as " + WiFi.localIP().toString());
      if(!mdnsUp && MDNS.begin(cfg.mdnsName.c_str())) {
        MDNS.addService("http", "tcp", 80);
        mdnsUp = true;
        logPrint("[I] Also at http://" + cfg.mdnsName + ".local");
      }
    } else {
      logPrint(F("[I] Dropped off the network"));
      if(mdnsUp) { MDNS.end(); mdnsUp = false; }
      staTryAt = millis();
    }
  }
  if(!staJoined && cfg.staName.length() && staTryAt != 0 && millis() - staTryAt > 25000) {
    logPrint("[I] Still trying to join " + cfg.staName);
    WiFi.begin(cfg.staName.c_str(), cfg.staPass.c_str());
    staTryAt = millis();
  }
}

//--------------------------------//WiFi server setup
//--------------------------------//The button remote, over ESP-NOW
//A XIAO ESP32C6 with three buttons, asleep until one is pressed. See BittenOS-Remote for its
//side. Packets come in on the WiFi task, so nothing here touches the panels, the filesystem or the
//config - a press is left in rmtBtnReq for loop() to pick up.
//
//Unicast, not broadcast, and only from the one remote that has been paired. That is less about
//secrecy than about feedback: a unicast ESP-NOW packet is acknowledged and a broadcast is not, so
//pairing is what lets the remote know its press arrived and go looking for the mask when it has
//moved channel.
#include <esp_now.h>
#include <esp_wifi.h>            //for the channel the access point ended up on

#define RMT_MAGIC 0x50524F54UL          //'PROT', shared with the remote
#define RMT_PROTO 3                     //3 added the gestures byte. 2 was press and hold only.
#define RMT_PAIR_SECS 30                //how long the pairing window stays open
enum : uint8_t { RMT_PRESS = 0, RMT_PAIR_REQ = 1, RMT_PAIR_ACK = 2, RMT_INFO = 3 };
enum : uint8_t { RMT_EV_PRESS = 0, RMT_EV_HOLD = 1, RMT_EV_DOUBLE = 2 };

struct __attribute__((packed)) RmtPacket {
  uint32_t magic;
  uint8_t  proto;
  uint8_t  type;
  uint8_t  button;
  uint8_t  event;       //RMT_EV_*
  uint8_t  battPct;
  uint8_t  channel;     //pair acknowledgement only: the channel the mask is on
  //Which gestures are worth waiting for, sent by the mask: bits 0-2 say button 0-2 has a double
  //tap action, bits 3-5 say it has a hold action. The remote decides press from hold from double
  //before it transmits, so without this it would have to wait out the double-tap window on every
  //single tap - a delay for a gesture that is not even configured.
  uint8_t  gestures;
  uint32_t seq;
};

//An action of "none" or empty is nothing to wait for, which is what the mask's own button does
//with cfg.btnDouble.
static uint8_t rmtGestureBits() {
  uint8_t g = 0;
  for(int i = 0; i < 3; i++) {
    if(cfg.rmtDAct[i] != "" && cfg.rmtDAct[i] != "none") g |= 1 << i;
    if(cfg.rmtHAct[i] != "" && cfg.rmtHAct[i] != "none") g |= 1 << (i + 3);
  }
  return g;
}

unsigned long rmtPairUntil = 0;         //pairing closes at this time; 0 = not pairing
static uint8_t rmtMacBytes[6];
static bool rmtHaveMac = false;
static uint32_t rmtLastSeq = 0;
static bool rmtStarted = false;

static bool rmtParseMac(const String &in, uint8_t *out) {
  unsigned int v[6];
  if(sscanf(in.c_str(), "%x:%x:%x:%x:%x:%x", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) != 6) return false;
  for(int i = 0; i < 6; i++) out[i] = (uint8_t)v[i];
  return true;
}

static String rmtFormatMac(const uint8_t *m) {
  char buf[18];
  snprintf(buf, sizeof(buf), "%02x:%02x:%02x:%02x:%02x:%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
  return String(buf);
}

static void rmtAddPeer(const uint8_t *mac) {
  esp_now_del_peer(mac);
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, mac, 6);
  peer.channel = 0;                     //0 = whatever channel the mask's radio is already on
  peer.ifidx = WIFI_IF_AP;              //the access point interface, which is the one the remote hears
  peer.encrypt = false;
  esp_now_add_peer(&peer);
}

static void rmtOnRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  if(len != (int)sizeof(RmtPacket)) return;
  RmtPacket p;
  memcpy(&p, data, sizeof(p));
  if(p.magic != RMT_MAGIC || p.proto != RMT_PROTO) return;

  if(p.type == RMT_PAIR_REQ) {
    if(rmtPairUntil == 0 || millis() > rmtPairUntil) return;   //not listening: ignore it
    memcpy(rmtMacBytes, info->src_addr, 6);
    rmtHaveMac = true;
    rmtLastSeq = 0;
    cfg.rmtMac = rmtFormatMac(rmtMacBytes);
    rmtPairUntil = 0;
    rmtPairedReq = true;                //loop() saves the config; this task must not

    //Answer with the channel we are on, so the remote can go straight there next time. Sent from
    //here rather than queued, because the remote only listens for a moment before moving on.
    uint8_t ch = 0;
    wifi_second_chan_t sec;
    esp_wifi_get_channel(&ch, &sec);
    rmtAddPeer(rmtMacBytes);
    RmtPacket ack = p;
    ack.type = RMT_PAIR_ACK;
    ack.channel = ch;
    ack.gestures = rmtGestureBits();    //so the very first press already knows what to wait for
    esp_now_send(rmtMacBytes, (uint8_t *)&ack, sizeof(ack));
    return;
  }

  if(p.type != RMT_PRESS || !rmtHaveMac) return;
  if(memcmp(info->src_addr, rmtMacBytes, 6) != 0) return;      //not our remote
  //Taken before the duplicate check: a retry is still a fresh measurement of how well the remote
  //is being heard, which is the one thing here that is worth knowing even about a repeat.
  if(info->rx_ctrl) rmtRssi = (int8_t)info->rx_ctrl->rssi;
  //The MAC layer retries, so the same press can land twice. A seq below the last one seen means
  //the remote restarted - a battery change - rather than a repeat, so that one is let through.
  if(p.seq == rmtLastSeq) return;
  //A gap in the sequence is presses that were sent and never arrived - the remote counts every
  //press whether or not it was acknowledged. Worth having as a number, because the alternative is
  //the wearer noticing the mask ignored them. A lower number means the remote restarted, when the
  //count no longer refers to anything.
  if(p.seq < rmtLastSeq) { rmtHeard = 0; rmtLost = 0; }
  else if(rmtLastSeq && p.seq > rmtLastSeq + 1) rmtLost += p.seq - rmtLastSeq - 1;
  rmtLastSeq = p.seq;
  rmtHeard++;
  rmtLastAt = millis();
  rmtLastBtn = (int8_t)p.button;
  rmtLastEvt = p.event;
  rmtEvtReq = p.event;
  rmtBtnReq = (int8_t)p.button;
  rmtInfoReq = true;                    //loop() sends the gestures back while it is still awake
}

//Tell the remote which gestures are configured. It caches the answer, so a button whose double
//tap has just been set behaves as a plain press for one more press and is right from then on.
void rmtSendInfo() {
  if(!rmtStarted || !rmtHaveMac) return;
  RmtPacket p = {};
  p.magic = RMT_MAGIC;
  p.proto = RMT_PROTO;
  p.type = RMT_INFO;
  p.battPct = 255;
  p.gestures = rmtGestureBits();
  esp_now_send(rmtMacBytes, (uint8_t *)&p, sizeof(p));
}

//Unpaired from the page. The MAC stays out of the peer table so a remote that is still holding
//the old pairing gets no acknowledgement, which is what tells it to go looking again.
void rmtForget() {
  if(rmtHaveMac) esp_now_del_peer(rmtMacBytes);
  rmtHaveMac = false;
  rmtLastSeq = 0;
  logPrint(F("[I] Remote unpaired"));
}

void rmtBegin() {
  if(rmtStarted) return;
  if(esp_now_init() != ESP_OK) { logPrint(F("[E] ESP-NOW would not start")); return; }
  esp_now_register_recv_cb(rmtOnRecv);
  rmtStarted = true;
  rmtHaveMac = cfg.rmtMac.length() && rmtParseMac(cfg.rmtMac, rmtMacBytes);
  if(rmtHaveMac) {
    rmtAddPeer(rmtMacBytes);
    logPrint("[I] Remote paired: " + cfg.rmtMac);
  } else {
    logPrint(F("[I] ESP-NOW up, no remote paired"));
  }
}

//A face name from the page goes straight into a path under /anims, so it must not be able to leave
//that folder: "../config.json" would otherwise overwrite or delete the settings.
static bool animNameOk(const String &name) {
  if(name.length() == 0 || name.length() > 40) return false;
  if(name.indexOf("..") >= 0 || name.indexOf('/') >= 0 || name.indexOf('\\') >= 0) return false;
  return true;
}

void startWiFiWeb() {
  //AP_STA runs both at once: the mask's own access point stays up whatever happens to the network
  //it is asked to join, so a wrong password here can never lock you out of your own mask.
  WiFi.mode(cfg.staEna ? WIFI_AP_STA : WIFI_AP);
  WiFi.softAP(cfg.wifiName, cfg.wifiPass);
  if(cfg.staEna && cfg.staName.length()) staBegin();
  rmtBegin();                            //ESP-NOW rides on the access point, so it starts here

  server.serveStatic("/", LittleFS, "/").setDefaultFile("index.html");

  server.on("/getfiles", HTTP_GET, [](AsyncWebServerRequest *request){ //returns current anim + all avaible anims
    if(getfilesProper) {
      getFilesFunc();
    }
    xSemaphoreTake(animQueueMutex, portMAX_DELAY);
    String out = currentAnim + ";" + getfilesCache;
    xSemaphoreGive(animQueueMutex);
    request->send(200, "text/plain", out);
  });

  server.on("/saveconfig", HTTP_GET, [](AsyncWebServerRequest *request){ //saves config
    //features enable
    cfg.getBool(request, "boopEna", cfg.boopEna);
    cfg.getBool(request, "speechEna", cfg.speechEna);
    cfg.getBool(request, "tiltEna", cfg.tiltEna);
    cfg.getBool(request, "bleEna", cfg.bleEna);
    cfg.getBool(request, "phoneEna", cfg.phoneEna);
    cfg.getBool(request, "oledEna", cfg.oledEna);
    cfg.getBool(request, "sleepEna", cfg.sleepEna);
    cfg.getBool(request, "transEna", cfg.transEna);
    cfg.getBool(request, "bobEna", cfg.bobEna);
    cfg.getBool(request, "boopCountEna", cfg.boopCountEna);
    //the cheek strip
    cfg.getBool(request, "stripEna", cfg.stripEna);
    cfg.getBool(request, "stripRevA", cfg.stripRevA);
    cfg.getBool(request, "stripRevB", cfg.stripRevB);
    cfg.getBool(request, "stripBlushEna", cfg.stripBlushEna);
    cfg.getBool(request, "stripIdleEna", cfg.stripIdleEna);
    cfg.getBool(request, "stripRaveEna", cfg.stripRaveEna);
    cfg.getBool(request, "stripFlareEna", cfg.stripFlareEna);
    cfg.getBool(request, "stripAutoEna", cfg.stripAutoEna);
    cfg.getBool(request, "stripProxEna", cfg.stripProxEna);
    cfg.getBool(request, "deathHoldEna", cfg.deathHoldEna);
    if(cfg.getInt(request, "stripAutoMin", cfg.stripAutoMin)) cfg.stripAutoMin = constrain(cfg.stripAutoMin, 1, 100);
    if(cfg.getInt(request, "stripRaveGain", cfg.stripRaveGain)) cfg.stripRaveGain = constrain(cfg.stripRaveGain, 25, 400);
    cfg.getBool(request, "stripBlushHold", cfg.stripBlushHold);
    if(cfg.getInt(request, "bStrip", cfg.bStrip)) cfg.bStrip = constrain(cfg.bStrip, 0, 255);
    if(cfg.getInt(request, "stripNum", cfg.stripNum)) cfg.stripNum = constrain(cfg.stripNum, 0, STRIP_MAX);
    if(cfg.getInt(request, "stripSplit", cfg.stripSplit)) cfg.stripSplit = constrain(cfg.stripSplit, 0, cfg.stripNum);
    if(cfg.getInt(request, "stripBlushNum", cfg.stripBlushNum)) cfg.stripBlushNum = constrain(cfg.stripBlushNum, 0, STRIP_MAX);
    if(cfg.getInt(request, "stripBlushMs", cfg.stripBlushMs)) cfg.stripBlushMs = constrain(cfg.stripBlushMs, 200, 20000);
    if(cfg.getString(request, "stripBlush", cfg.stripBlushStr))
      cfg.stripBlushCol = strtol(cfg.stripBlushStr.c_str() + 1, NULL, 16);
    if(cfg.getString(request, "stripBlushMap", cfg.stripBlushMap) && cfg.stripBlushMap.length() > STRIP_MAX)
      cfg.stripBlushMap = cfg.stripBlushMap.substring(0, STRIP_MAX);
    cfg.getBool(request, "boopLightEna", cfg.boopLightEna);
    if(cfg.getBool(request, "oledFlip", cfg.oledFlip)) oledFlipReq = true; //the loop task talks to the screen
    if(cfg.getInt(request, "boopShade", cfg.boopShade)) cfg.boopShade = constrain(cfg.boopShade, 5, 90);
    //auto-brightness: any change takes a fresh look at the light straight away
    bool autoChanged = false;
    autoChanged |= cfg.getBool(request, "autoBriEna", cfg.autoBriEna);
    if(cfg.getString(request, "autoBriMode", cfg.autoBriMode)) {
      autoChanged = true;
      if(cfg.autoBriMode != "blank" && cfg.autoBriMode != "live" && cfg.autoBriMode != "hybrid") cfg.autoBriMode = "blank";
    }
    if(cfg.getInt(request, "autoBriSecs", cfg.autoBriSecs)) { autoChanged = true; cfg.autoBriSecs = constrain(cfg.autoBriSecs, 5, 3600); }
    if(cfg.getInt(request, "autoBriMin", cfg.autoBriMin)) { autoChanged = true; cfg.autoBriMin = constrain(cfg.autoBriMin, 0, 15); }
    if(cfg.getInt(request, "autoBriMax", cfg.autoBriMax)) { autoChanged = true; cfg.autoBriMax = constrain(cfg.autoBriMax, 0, 15); }
    if(cfg.getInt(request, "autoBriDark", cfg.autoBriDark)) { autoChanged = true; cfg.autoBriDark = constrain(cfg.autoBriDark, 0, 65000); }
    if(cfg.getInt(request, "autoBriBright", cfg.autoBriBright)) { autoChanged = true; cfg.autoBriBright = constrain(cfg.autoBriBright, 1, 65535); }
    if(autoChanged) autoBriMeasureReq = true;
    if(cfg.getInt(request, "boopCount", cfg.boopCount)) boopCountDirty = false; //the Reset button
    cfg.getInt(request, "transMs", cfg.transMs);
    cfg.getFloat(request, "sleepTol", cfg.sleepTol);
    //brightness
    cfg.getInt(request, "bEar", cfg.bEar);
    cfg.getInt(request, "bVisor", cfg.bVisor);
    if(cfg.getInt(request, "bOled", cfg.bOled)) {
        cfg.bOled = constrain(cfg.bOled, 0, 4);
        oledBrightReq = true;              //the loop task talks to the screen, not the web task
    }
    //animation settings
    cfg.getInt(request, "rbSpeed", cfg.rbSpeed);
    cfg.getInt(request, "rbWidth", cfg.rbWidth);
    cfg.getInt(request, "spMin", cfg.spMin);
    cfg.getInt(request, "spMax", cfg.spMax);
    cfg.getInt(request, "spTrig", cfg.spTrig);
    //tilt animations
    cfg.getString(request, "aTilt", cfg.aTilt);
    cfg.getString(request, "aTilt2", cfg.aTilt2);
    cfg.getString(request, "aBoop", cfg.aBoop);
    cfg.getString(request, "aSleep", cfg.aSleep);
    //the order Next / Previous face step through, and the faces they pass over
    cfg.getString(request, "faceOrder", cfg.faceOrder);
    cfg.getString(request, "faceSkip", cfg.faceSkip);
    cfg.getString(request, "sndNames", cfg.sndNames);       //the app's soundboard, for the pickers
    cfg.getString(request, "aMilestone", cfg.aMilestone);
    cfg.getString(request, "aSass", cfg.aSass);
    for(int i = 0; i < 3; i++) {
      String k = "rmt" + String(i);
      cfg.getString(request, k.c_str(), cfg.rmtAct[i]);
      cfg.getString(request, (k + "Face").c_str(), cfg.rmtFace[i]);
      if(cfg.getInt(request, (k + "Phrase").c_str(), cfg.rmtPhrase[i])) cfg.rmtPhrase[i] = constrain(cfg.rmtPhrase[i], 0, SND_SLOTS - 1);
      cfg.getString(request, (k + "H").c_str(), cfg.rmtHAct[i]);
      cfg.getString(request, (k + "HFace").c_str(), cfg.rmtHFace[i]);
      if(cfg.getInt(request, (k + "HPhrase").c_str(), cfg.rmtHPhrase[i])) cfg.rmtHPhrase[i] = constrain(cfg.rmtHPhrase[i], 0, SND_SLOTS - 1);
      cfg.getString(request, (k + "D").c_str(), cfg.rmtDAct[i]);
      cfg.getString(request, (k + "DFace").c_str(), cfg.rmtDFace[i]);
      if(cfg.getInt(request, (k + "DPhrase").c_str(), cfg.rmtDPhrase[i])) cfg.rmtDPhrase[i] = constrain(cfg.rmtDPhrase[i], 0, SND_SLOTS - 1);
    }
    //button
    cfg.getString(request, "btnShort", cfg.btnShort);
    cfg.getString(request, "btnDouble", cfg.btnDouble);
    cfg.getString(request, "btnHold", cfg.btnHold);
    cfg.getString(request, "btnShortFace", cfg.btnShortFace);
    cfg.getString(request, "btnDoubleFace", cfg.btnDoubleFace);
    cfg.getString(request, "btnHoldFace", cfg.btnHoldFace);
    if(cfg.getInt(request, "btnHoldMs", cfg.btnHoldMs)) cfg.btnHoldMs = constrain(cfg.btnHoldMs, 300, 5000);
    if(cfg.getInt(request, "btnShortPhrase", cfg.btnShortPhrase)) cfg.btnShortPhrase = constrain(cfg.btnShortPhrase, 0, SND_SLOTS - 1);
    if(cfg.getInt(request, "btnDoublePhrase", cfg.btnDoublePhrase)) cfg.btnDoublePhrase = constrain(cfg.btnDoublePhrase, 0, SND_SLOTS - 1);
    if(cfg.getInt(request, "btnHoldPhrase", cfg.btnHoldPhrase)) cfg.btnHoldPhrase = constrain(cfg.btnHoldPhrase, 0, SND_SLOTS - 1);
    //quick phrases, one slot per request: phraseN, phraseSpeedN, phraseOnceN
    for(int i = 0; i < 6; i++) {
      cfg.getString(request, ("phrase" + String(i)).c_str(), cfg.phrase[i]);
      if(cfg.getInt(request, ("phraseSpeed" + String(i)).c_str(), cfg.phraseSpeed[i]))
        cfg.phraseSpeed[i] = constrain(cfg.phraseSpeed[i], 20, 300);
      cfg.getBool(request, ("phraseOnce" + String(i)).c_str(), cfg.phraseOnce[i]);
    }
    //sleep
    cfg.getBool(request, "sleepDeepEna", cfg.sleepDeepEna);
    if(cfg.getInt(request, "sleepDeepMins", cfg.sleepDeepMins)) cfg.sleepDeepMins = constrain(cfg.sleepDeepMins, 0, 240);
    cfg.getBool(request, "wakeFlickEna", cfg.wakeFlickEna);
    cfg.getBool(request, "wakeFlickBoot", cfg.wakeFlickBoot);
    cfg.getBool(request, "bootBarEna", cfg.bootBarEna);
    if(cfg.getInt(request, "bootBarMs", cfg.bootBarMs)) cfg.bootBarMs = constrain(cfg.bootBarMs, 300, 8000);
    if(cfg.getString(request, "wakeFlickStyle", cfg.wakeFlickStyle)) {
      if(cfg.wakeFlickStyle != "crt" && cfg.wakeFlickStyle != "tube") cfg.wakeFlickStyle = "crt";
    }
    if(cfg.getInt(request, "wakeFlickMs", cfg.wakeFlickMs)) cfg.wakeFlickMs = constrain(cfg.wakeFlickMs, 300, 8000);
    if(cfg.getInt(request, "wakeFlickGlitch", cfg.wakeFlickGlitch)) cfg.wakeFlickGlitch = constrain(cfg.wakeFlickGlitch, 0, 2);
    if(cfg.getString(request, "blinkMode", cfg.blinkMode)) {
      if(cfg.blinkMode != "face" && cfg.blinkMode != "blink" && cfg.blinkMode != "still") cfg.blinkMode = "face";
      blinkCachedAnim = "";                //look at the face again under the new setting
      instantReload = true;
    }
    if(cfg.getInt(request, "blinkDoublePct", cfg.blinkDoublePct)) cfg.blinkDoublePct = constrain(cfg.blinkDoublePct, 0, 100);
    if(cfg.getInt(request, "boopMilestone", cfg.boopMilestone)) cfg.boopMilestone = constrain(cfg.boopMilestone, 0, 10000);
    if(cfg.getInt(request, "sassBoops", cfg.sassBoops)) cfg.sassBoops = constrain(cfg.sassBoops, 0, SASS_HISTORY);
    if(cfg.getInt(request, "sassSecs", cfg.sassSecs)) cfg.sassSecs = constrain(cfg.sassSecs, 2, 60);
    if(cfg.getString(request, "mouthMode", cfg.mouthMode)) {
      if(cfg.mouthMode != "flap" && cfg.mouthMode != "shapes") cfg.mouthMode = "shapes";
    }
    //tilt neutral
    cfg.getFloat(request, "neutralX", cfg.neutralX);
    cfg.getFloat(request, "neutralY", cfg.neutralY);
    cfg.getFloat(request, "neutralZ", cfg.neutralZ);
    //tilt triggers
    cfg.getFloat(request, "tiltX", cfg.tiltX);
    cfg.getFloat(request, "tilt2X", cfg.tilt2X);
    cfg.getFloat(request, "tilt2Y", cfg.tilt2Y);
    cfg.getFloat(request, "tilt2Z", cfg.tilt2Z);
    cfg.getFloat(request, "tiltY", cfg.tiltY);
    cfg.getFloat(request, "tiltZ", cfg.tiltZ);
    if(cfg.getFloat(request, "tiltTrig", cfg.tiltTrig)) cfg.tiltTrig = constrain(cfg.tiltTrig, 0.2f, 1.5f);
    //RGB visor color
    if(cfg.getString(request, "visColor", cfg.visColorStr))
        cfg.visColor = strtol(cfg.visColorStr.c_str() + 1, NULL, 16);
    //wifi: the mask's own access point
    cfg.getString(request, "wifiName", cfg.wifiName);
    cfg.getString(request, "wifiPass", cfg.wifiPass);
    //wifi: a network to join as well. Applied without a restart, so the page can say what happened.
    {
      bool wasEna = cfg.staEna;
      String wasName = cfg.staName, wasPass = cfg.staPass;
      cfg.getBool(request, "staEna", cfg.staEna);
      cfg.getString(request, "staName", cfg.staName);
      cfg.getString(request, "staPass", cfg.staPass);
      if(cfg.getString(request, "mdnsName", cfg.mdnsName)) {
        cfg.mdnsName.toLowerCase();                    //.local names are case-insensitive; keep one spelling
        if(cfg.mdnsName == "") cfg.mdnsName = "protogen";
      }
      if(cfg.staEna != wasEna || cfg.staName != wasName || cfg.staPass != wasPass) staApplyReq = true;
    }
    //boop threshold
    cfg.getInt(request, "boopThresh", cfg.boopThresh);
    if(cfg.getInt(request, "boopConfirm", cfg.boopConfirm)) cfg.boopConfirm = constrain(cfg.boopConfirm, 2, 10);
    if(cfg.getInt(request, "eggPresses", cfg.eggPresses)) cfg.eggPresses = constrain(cfg.eggPresses, 3, 10);
    cfg.getString(request, "eggAction", cfg.eggAction);
    cfg.getInt(request, "sleepMins", cfg.sleepMins);
    delay(25);
    if(cfg.save()) {
      instantReload = true;
      request->redirect("/saved.html?main");
    } else {
      request->send(200, "text/plain", F("Saving config failed!"));
    }
  });

  server.on("/savefile", HTTP_POST, [](AsyncWebServerRequest *request){ //saves data from POST to file
    if(request->hasParam("file", true) && request->hasParam("content", true)) {
      if(!animNameOk(request->getParam("file", true)->value())) {
        request->send(200, "text/plain", F("That isn't a usable face name"));
        return;
      }
      File file = LittleFS.open("/anims/"+request->getParam("file", true)->value()+".json", "w");
      if (!file) {
        logPrint(F("[E] There was an error opening the file for saving an animation!"));
        file.close();
        request->send(200, "text/plain", F("Error opening file for writing!"));
      } else {
        logPrint(F("[I] File saved!"));
        file.print(request->getParam("content", true)->value());
        file.close();
        getfilesProper = true;
        request->redirect("/saved.html?anim");
      }
    } else {
      request->send(200, "text/plain", F("No valid parameters detected!"));
    }
  });

  server.on("/deletefile", HTTP_GET, [](AsyncWebServerRequest *request){ //deletes asked file
    if(request->hasParam("file")) {
      if(!animNameOk(request->getParam("file")->value())) {
        request->send(200, "text/plain", F("That isn't a usable face name"));
        return;
      }
      LittleFS.remove("/anims/"+request->getParam("file")->value());
      getfilesProper = true;
      request->redirect("/saved.html?main");
    } else {
      request->send(200, "text/plain", F("Parameter 'file' not present!"));
    }
  });

  server.on("/change", HTTP_GET, [](AsyncWebServerRequest *request){ //queues anim from selected avaible anims, loop() loads it
    if(request->hasParam("anim")) {
      String anim = request->getParam("anim")->value();
      if(animNameOk(anim) && LittleFS.exists("/anims/"+anim)) {
        xSemaphoreTake(animQueueMutex, portMAX_DELAY);
        animToLoad = anim;
        xSemaphoreGive(animQueueMutex);
        request->redirect("/saved.html?main");
      } else {
        request->send(200, "text/plain", F("Loading animation has failed!"));
      }
    } else {
      request->send(200, "text/plain", F("No valid parameters detected!"));
    }
  });

  server.on("/change", HTTP_POST, [](AsyncWebServerRequest *request){ //queues anim from POST request, loop() loads it
    if(request->hasParam("anim", true)) {
      xSemaphoreTake(animQueueMutex, portMAX_DELAY);
      postAnimToLoad = request->getParam("anim", true)->value();
      xSemaphoreGive(animQueueMutex);
      request->redirect("/saved.html?main");
    } else {
      request->send(200, "text/plain", F("No valid parameters detected!"));
    }
  });

  server.on("/savescreen", HTTP_POST, [](AsyncWebServerRequest *request){ //the screen designer saving a layout
    if(!request->hasParam("layout", true)) {
      request->send(200, "text/plain", F("No layout sent"));
      return;
    }
    String layout = request->getParam("layout", true)->value();
    //Either shape is valid: pages, or the flat element list saved before pages existed. Checking for
    //one or the other before overwriting the file, so a truncated upload cannot wipe the layout.
    if(layout.indexOf("\"pages\"") < 0 && layout.indexOf("\"elements\"") < 0) {
      request->send(200, "text/plain", F("That doesn't look like a screen layout"));
      return;
    }
    File f = LittleFS.open("/screen.json", "w");
    if(!f) {
      request->send(200, "text/plain", F("Could not open screen.json"));
      return;
    }
    f.print(layout);
    f.close();
    screenReloadReq = true;                       //the loop task re-reads it and redraws
    logPrint(F("[I] Screen layout saved"));
    request->send(200, "text/plain", "ok");
  });

  //Voice over WiFi. Nothing is sent back up the socket; a close is all the page has to say.
  micWs.onEvent([](AsyncWebSocket *s, AsyncWebSocketClient *c, AwsEventType type,
                   void *arg, uint8_t *data, size_t len){
    if(type == WS_EVT_CONNECT) logPrint(F("[I] Voice over WiFi: a page started listening"));
    else if(type == WS_EVT_DISCONNECT) logPrint(F("[I] Voice over WiFi: the page stopped listening"));
  });
  server.addHandler(&micWs);
  //The app knocks on this port; whoever knocked last is who the voice goes to.
  if(micUdp.listen(MICUDP_PORT)) {
    micUdp.onPacket([](AsyncUDPPacket p){
      if(p.length() >= 5 && memcmp(p.data(), "BVOXH", 5) == 0) {
        micUdpPeerIp = (uint32_t)p.remoteIP();
        micUdpPeerPort = p.remotePort();
        micUdpHeardAt = millis();
      }
    });
  }

  server.on("/micstream", HTTP_GET, [](AsyncWebServerRequest *request){ //what the page needs to play it
    if(request->hasParam("gain")) {
      cfg.micStreamGain = constrain(request->getParam("gain")->value().toInt(), 25, 4000);
      cfg.save();
    }
    JsonDocument d;
    d["rate"] = MIC_STREAM_RATE;
    d["chunk"] = MICST_CHUNK;
    d["gain"] = cfg.micStreamGain;
    d["listeners"] = micWs.count() + (micUdpAlive() ? 1 : 0);
    d["ready"] = micI2SReady && micIs("I2S");
    d["type"] = micMode;
    d["drops"] = micStDrops;
    d["sent"] = micStSent;
    d["lagMs"] = (int)((micStWrite - micStRead) * 1000UL / MIC_STREAM_RATE);
    d["udpPort"] = MICUDP_PORT;
    d["udpChunk"] = MICUDP_CHUNK;
    d["udpListening"] = micUdpAlive();
    d["udpSent"] = micUdSent;
    d["udpDrops"] = micUdDrops;
    String out;
    serializeJson(d, out);
    request->send(200, "application/json", out);
  });

  server.on("/miccal", HTTP_GET, [](AsyncWebServerRequest *request){ //listen to the silence, store it as the quiet level
    if(!cfg.speechEna) {
      request->send(200, "text/plain", F("Turn Speech on first"));
      return;
    }
    micCalReq = true;                      //the loop task reads the mic; the web task never does
    request->send(200, "text/plain", "ok");
  });

  server.on("/micloud", HTTP_GET, [](AsyncWebServerRequest *request){ //talk normally: sets Range from what it hears
    if(!cfg.speechEna) {
      request->send(200, "text/plain", F("Turn Speech on first"));
      return;
    }
    micLoudReq = true;
    request->send(200, "text/plain", "ok");
  });

  server.on("/mictest", HTTP_GET, [](AsyncWebServerRequest *request){ //two seconds quiet, three talking, two numbers back
    if(!cfg.speechEna) {
      request->send(200, "text/plain", F("Turn Speech on first"));
      return;
    }
    micTestReq = true;
    request->send(200, "text/plain", "ok");
  });

  server.on("/autobri", HTTP_GET, [](AsyncWebServerRequest *request){ //measure=1: look at the light now
    if(request->hasParam("measure")) autoBriMeasureReq = true; //the loop task does it; the web task never touches I2C
    request->send(200, "text/plain", "ok");
  });

  server.on("/settime", HTTP_GET, [](AsyncWebServerRequest *request){ //the page tells the mask what time it is
    if(!request->hasParam("mins")) {
      request->send(200, "text/plain", F("No time given"));
      return;
    }
    int mins = request->getParam("mins")->value().toInt();
    if(mins < 0 || mins > 1439) {
      request->send(200, "text/plain", F("Minutes must be 0 to 1439"));
      return;
    }
    clockSetTo = (uint32_t)mins;
    clockSetAt = millis();
    if(request->hasParam("h24")) clockIs24 = request->getParam("h24")->value() == "1";
    request->send(200, "text/plain", "ok");
  });

  server.on("/phrase", HTTP_GET, [](AsyncWebServerRequest *request){ //show a saved phrase: ?slot=0..5
    if(!request->hasParam("slot")) {
      request->send(200, "text/plain", F("No slot given"));
      return;
    }
    int slot = request->getParam("slot")->value().toInt();
    if(slot < 0 || slot > 5) {
      request->send(200, "text/plain", F("Slot must be 0 to 5"));
      return;
    }
    if(cfg.phrase[slot] == "") {
      request->send(200, "text/plain", F("That phrase is empty"));
      return;
    }
    phraseRequest = slot;                  //the loop task builds it; the web task never loads faces
    request->send(200, "text/plain", "ok");
  });

  server.on("/boopcal", HTTP_GET, [](AsyncWebServerRequest *request){ //measure the resting reading
    boopCalRequest = true;                 //the loop task does it; the web task never touches I2C
    request->send(200, "text/plain", "ok");
  });

  server.on("/heap", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send(200, "text/plain", String(ESP.getFreeHeap()));
  });

  server.on("/stats", HTTP_GET, [](AsyncWebServerRequest *request){ //system monitor for the homepage; no I2C here, sensor state is what loop() found
    xSemaphoreTake(animQueueMutex, portMAX_DELAY);
    String anim = currentAnim;
    xSemaphoreGive(animQueueMutex);
    JsonDocument st;
    st["fw"] = "BittenOS";
    st["fwVer"] = BITTENOS_FW;                                            //how the app knows it found a mask
    if(request->hasParam("app")) sndNoteApp((uint32_t)request->client()->remoteIP());   //where to send sounds
    st["snd"] = sndSeq;                                               //sounds asked for since boot
    st["sndSlot"] = sndSlot;
    st["uptime"] = millis() / 1000;
    st["heapFree"] = ESP.getFreeHeap();
    st["heapSize"] = ESP.getHeapSize();
    st["psramFree"] = ESP.getFreePsram();
    st["psramSize"] = ESP.getPsramSize();
    st["fsUsed"] = LittleFS.usedBytes();
    st["fsTotal"] = LittleFS.totalBytes();
    st["tempC"] = temperatureRead();
    st["loopHz"] = loopsPerSec;
    st["wifiClients"] = WiFi.softAPgetStationNum();
    st["staOn"] = cfg.staEna;                                         //joining a network is switched on
    st["staJoined"] = staJoined;                                      //and it actually got on
    st["staIp"] = staJoined ? WiFi.localIP().toString() : String("");
    st["staRssi"] = staJoined ? WiFi.RSSI() : 0;
    st["staName"] = cfg.staName;
    st["mdns"] = cfg.mdnsName;
    st["rmtPaired"] = cfg.rmtMac.length() > 0;
    st["rmtRssi"] = rmtRssi;
    st["rmtAgoMs"] = rmtLastAt ? (long)(millis() - rmtLastAt) : -1;   //-1: nothing since boot
    st["rmtBtn"] = rmtLastBtn;
    st["rmtEvt"] = rmtLastEvt;
    st["rmtHeard"] = rmtHeard;
    st["rmtLost"] = rmtLost;
    st["tilt"] = tiltInitDone;
    st["boop"] = ToFInitDone;
    st["boops"] = cfg.boopCount;
    st["i2c"] = i2cFound;
    st["boopRaw"] = apdsprox;
    st["boopBase"] = boopFloor < 0 ? 0 : (int)(boopFloor + 0.5f);   //the tracked resting level
    st["boopSig"] = boopSignal();
    st["als0"] = alsCh0;
    st["als1"] = alsCh1;
    st["lightNormal"] = lightNormal < 0 ? -1 : (int)(lightNormal + 0.5f);
    st["shade"] = shadeNow;                                           //percent darker than normal, right now
    st["lightOk"] = lightNormal >= LIGHT_MIN;                         //bright enough for the shadow check
    st["boopsIgnored"] = boopsIgnored;
    st["booping"] = booping;
    st["oled"] = oledInitDone;
    st["mic"] = cfg.speechEna ? micVolume : -1;                       //0-100; -1 when Speech is off
    st["rave"] = raveActive;
    st["raveMode"] = raveMode;
    st["strip"] = cfg.stripEna;
    st["stripTest"] = stripTest;
    st["death"] = deathActive;
    st["stripBri"] = (int)lroundf(cfg.bStrip * stripAmbientScale());   //after the room has had its say
    st["raveMic"] = raveUseMic;
    st["micRaw"] = micRawMid;                                         //middle of the swing: near half the supply if wired right
    st["micSwing"] = (int)(micSwing + 0.5f);                          //how loud it is, peak to peak over 25 ms
    st["micQuiet"] = (int)(micNoise + 0.5f);                          //the room's own noise floor
    st["micCal"] = micCalUntil != 0;
    st["micLoud"] = micLoudUntil != 0;                                //measuring a speaking voice
    st["micGain"] = micGainHint;                                      //0 unmeasured, 1 ok, 2 turn up, 3 turn down
    st["micTest"] = micTestPhase;                                     //1 keep quiet, 2 talk, 3 done
    st["micTestQuiet"] = micTestQuiet > 90000 ? -1 : (int)(micTestQuiet + 0.5f);
    st["micTestLoud"] = (int)(micTestLoud + 0.5f);
    st["clockMins"] = clockMinutesNow();                              //-1 until a phone says what time it is
    st["clock24"] = clockIs24;
    st["micType"] = micMode;                                          //I2S or ANALOG: a digital mic has no gain pot
    st["micReady"] = micIs("I2S") ? micI2SReady : true;
    st["micListeners"] = micWs.count() + (micUdpAlive() ? 1 : 0);    //pages and the app listening over WiFi
    st["micDrops"] = micStDrops;
    st["speaking"] = speaking;
    st["bright"] = visorBright();                                     //what the panels are actually set to
    st["autoLevel"] = autoLevel;                                      //-1 until auto-brightness has a reading
    st["ambient"] = ambient;                                          //the light reading brightness was last set from
    st["ambientLive"] = ambientLive < 0 ? -1 : (int)(ambientLive + 0.5f);
    st["measuredAgo"] = lastMeasureAt ? (millis() - lastMeasureAt) / 1000 : -1;
    st["display"] = displayOn;
    st["sleeping"] = sleeping;
    st["anim"] = anim;
    st["healthSeq"] = healthSeq;                                      //goes up once per new problem
    JsonArray hb = st["healthBad"].to<JsonArray>();                   //parts not working right now
    for(int p = 0; p < HP_COUNT; p++) if(health[p].warned) hb.add(healthIds[p]);
    st["frame"] = currentVisorFrame;
    st["frames"] = visorNow ? visorNow->numOfFrames : 0;
    String out;
    serializeJson(st, out);
    request->send(200, "application/json", out);
  });

  server.on("/sleep", HTTP_GET, [](AsyncWebServerRequest *request){ //sleeping face: state=on|off|toggle, no param = report
    if(request->hasParam("state")) {
      String state = request->getParam("state")->value();
      if(state != "on" && state != "off" && state != "toggle") {
        request->send(200, "text/plain", F("Invalid state"));
        return;
      }
      bool want = (state == "toggle") ? !sleeping : (state == "on");
      sleepRequest = want ? 1 : -1; //loop() does the face change
      request->send(200, "text/plain", want ? "on" : "off");
      return;
    }
    request->send(200, "text/plain", sleeping ? "on" : "off");
  });

  server.on("/display", HTTP_GET, [](AsyncWebServerRequest *request){ //visor panels on/off while the ESP keeps running: state=on|off|toggle, no param = report
    if(request->hasParam("state")) {
      String state = request->getParam("state")->value();
      if(state != "on" && state != "off" && state != "toggle") {
        request->send(200, "text/plain", F("Invalid state"));
        return;
      }
      displayOn = (state == "toggle") ? !displayOn : (state == "on");
      displayDirty = true;
    }
    request->send(200, "text/plain", displayOn ? "on" : "off");
  });

  server.on("/rave", HTTP_GET, [](AsyncWebServerRequest *request){ //rave mode: mode, go, stop
    if(visorType != "MAX72XX") { request->send(200, "text/plain", F("Only MAX7219 panels")); return; }
    if(request->hasParam("mode")) raveModeReq = (int8_t)constrain(request->getParam("mode")->value().toInt(), 0, 1);
    if(request->hasParam("mic")) raveMicReq = request->getParam("mic")->value().toInt() ? 1 : 0;
    if(request->hasParam("cheeks")) {       //the same setting the Cheek strip section holds
      cfg.stripRaveEna = request->getParam("cheeks")->value().toInt() != 0;
      cfg.save();
    }
    if(request->hasParam("go")) raveStartReq = true;
    else if(request->hasParam("stop")) raveStopReq = true;
    JsonDocument d;                         //answers with what was asked for: loop() applies it next
    d["on"] = raveStopReq ? false : (raveStartReq || raveActive);
    d["mode"] = raveModeReq >= 0 ? raveModeReq : raveMode;
    d["mic"] = raveMicReq >= 0 ? (raveMicReq == 1) : raveUseMic;
    d["cheeks"] = cfg.stripRaveEna;
    String out;
    serializeJson(d, out);
    request->send(200, "application/json", out);
  });

  server.on("/strip", HTTP_GET, [](AsyncWebServerRequest *request){ //cheek strip bench test: on, n, bri, test
    //bri is live so the slider can be dragged; save=1 writes it, the way /brightness does
    if(request->hasParam("bri")) {
      cfg.bStrip = constrain(request->getParam("bri")->value().toInt(), 0, 255);
      if(request->hasParam("save") && !cfg.save()) { request->send(500, "text/plain", F("Could not save")); return; }
    }
    if(request->hasParam("test")) stripTest = (uint8_t)constrain(request->getParam("test")->value().toInt(), 0, 5);
    if(request->hasParam("boop")) { stripBoopAt = millis(); stripBoopHeld = false; }  //try it without the snout
    if(request->hasParam("id")) {       //light one LED white, so the diagram can say which is which
      stripIdAt = (int16_t)constrain(request->getParam("id")->value().toInt(), -1, STRIP_MAX - 1);
      stripIdUntil = millis() + 1200;
    }
    if(request->hasParam("drv")) {            //flip drivers on the bench without a reflash
      stripDrv = request->getParam("drv")->value().toInt() ? 1 : 0;
      if(stripDrv) { pinMode(stripPin, OUTPUT); }   //RMT leaves the pin to itself; take it back
    }
    if(request->hasParam("pin")) {            //255 = back to all of them; otherwise one of the candidates
      int want = request->getParam("pin")->value().toInt();
      uint32_t m = 0;
      for(uint8_t i = 0; i < sizeof(STRIP_PINS); i++)
        if(want == 255 || want == STRIP_PINS[i]) { pinMode(STRIP_PINS[i], OUTPUT); m |= 1UL << STRIP_PINS[i]; }
      if(m) {                                 //an unknown pin is ignored rather than leaving nothing driven
        for(uint8_t i = 0; i < sizeof(STRIP_PINS); i++)
          if(!(m & (1UL << STRIP_PINS[i]))) digitalWrite(STRIP_PINS[i], LOW);
        stripMask = m;
        if(want != 255) stripPin = (uint8_t)want;
      }
    }
    JsonDocument d;
    d["on"] = cfg.stripEna; d["n"] = cfg.stripNum; d["bri"] = cfg.bStrip; d["test"] = stripTest;
    d["drv"] = stripDrv ? "bitbang" : "fastled";
    JsonArray pa = d["pins"].to<JsonArray>();
    for(uint8_t i = 0; i < sizeof(STRIP_PINS); i++)
      if(stripMask & (1UL << STRIP_PINS[i])) pa.add(STRIP_PINS[i]);
    String out;
    serializeJson(d, out);
    request->send(200, "application/json", out);
  });

  server.on("/death", HTTP_GET, [](AsyncWebServerRequest *request){ //the fake low-battery death
    if(visorType != "MAX72XX") { request->send(200, "text/plain", F("Only MAX7219 panels")); return; }
    if(request->hasParam("go")) deathStartReq = true;
    else if(request->hasParam("stop")) deathStopReq = true;
    request->send(200, "application/json", String(F("{\"on\":")) + (deathStopReq ? "false" : "true") + "}");
  });

  server.on("/dino", HTTP_GET, [](AsyncWebServerRequest *request){ //the game on the maw: go, jump, stop
    if(visorType != "MAX72XX") { request->send(200, "text/plain", F("Only MAX7219 panels")); return; }
    if(request->hasParam("go")) dinoStartReq = true;
    else if(request->hasParam("jump")) dinoJumpReq = true;
    else if(request->hasParam("stop")) dinoStopReq = true;
    JsonDocument d;                         //the page shows the score while it plays
    d["on"] = dinoActive;
    d["score"] = dinoScore;
    d["best"] = cfg.dinoBest;
    String out;
    serializeJson(d, out);
    request->send(200, "application/json", out);
  });

  server.on("/pair", HTTP_GET, [](AsyncWebServerRequest *request){ //listen for a remote to pair
    if(request->hasParam("go")) rmtPairUntil = millis() + RMT_PAIR_SECS * 1000UL;
    else if(request->hasParam("stop")) rmtPairUntil = 0;
    else if(request->hasParam("forget")) { cfg.rmtMac = ""; cfg.save(); rmtForget(); }
    JsonDocument d;
    d["mac"] = cfg.rmtMac;
    d["pairing"] = rmtPairUntil && millis() < rmtPairUntil;
    d["secsLeft"] = (rmtPairUntil && millis() < rmtPairUntil) ? (int)((rmtPairUntil - millis()) / 1000) : 0;
    String out;
    serializeJson(d, out);
    request->send(200, "application/json", out);
  });

  server.on("/slots", HTTP_GET, [](AsyncWebServerRequest *request){ //the slot machine on the maw
    if(visorType != "MAX72XX") { request->send(200, "text/plain", F("Only MAX7219 panels")); return; }
    if(request->hasParam("table")) slotTableReq = request->getParam("table")->value() == "1" ? 1 : 0;
    else if(request->hasParam("go")) { if(slotTable) slotSpinReq = true; else slotStartReq = true; }
    else if(request->hasParam("stop")) slotStopReq = true;
    JsonDocument d;                         //the page follows along while the reels spin
    d["on"] = slotActive || slotTableReq == 1;     //so a page that just put the table up keeps watching
    d["table"] = slotTable || slotTableReq == 1;   //boop to spin is up, or about to be   //boop to spin is up, or about to be
    d["outcome"] = slotOutcome;             //-1 spinning, 0 no luck, 1 triple sevens
    d["wins"] = cfg.slotWins;
    d["spins"] = cfg.slotSpins;
    String out;
    serializeJson(d, out);
    request->send(200, "application/json", out);
  });

  server.on("/wakeflick", HTTP_GET, [](AsyncWebServerRequest *request){ //play the wake-up warm-up without waiting for a deep sleep
    if(visorType != "MAX72XX") { request->send(200, "text/plain", F("Only MAX7219 panels flicker")); return; }
    if(!cfg.wakeFlickEna) { request->send(200, "text/plain", F("Wake-up flicker is switched off")); return; }
    wakeFlickReq = true;                 //the panels belong to the loop task
    request->send(200, "text/plain", F("ok"));
  });

  server.on("/brightness", HTTP_GET, [](AsyncWebServerRequest *request){ //MAX7219 brightness 0-15, save=1 also stores it
    if(request->hasParam("value")) {
      int value = request->getParam("value")->value().toInt();
      if(value >= 0 && value <= 15) {
        cfg.bVisor = value;
        brightnessDirty = true;
        if(request->hasParam("save")) {
          cfg.save();
        }
        request->send(200, "text/plain", "Set brightness to: " + String(value));
      } else {
        request->send(200, "text/plain", F("Invalid brightness"));
      }
    } else {
      request->send(200, "text/plain", F("No valid parameters detected!"));
    }
  });

  server.on("/gyro", HTTP_GET, [](AsyncWebServerRequest *request){ //latest accelerometer reading (x;y;z in g), read by loop()
    if(!tiltInitDone) {
      request->send(200, "text/plain", F("Tilt sensor (BMI270) not found"));
      return;
    }
    request->send(200, "text/plain", String(floor(accelX*100)/100)+";"+String(floor(accelY*100)/100)+";"+String(floor(accelZ*100)/100));
  });

  server.on("/tof", HTTP_GET, [](AsyncWebServerRequest *request){ //current boop sensor reading, for setting the Boop distance
    if(!ToFInitDone) {
      request->send(200, "text/plain", F("Boop sensor not found"));
    } else if (boopIsApds()) {
      request->send(200, "text/plain", String(boopSignal())); //read by loop(), not from the web task
    } else if (boopIs("VL53L1X")) {
      if (vl53.dataReady()) {
        request->send(200, "text/plain", String(vl53.distance()));
      } else {
        request->send(200, "text/plain", F("Data not ready!"));
      }
    } else {
      request->send(200, "text/plain", F("No distance sensor configured"));
    }
  });
  
  server.on("/log", HTTP_GET, [](AsyncWebServerRequest *request) {
    request->send(200, "text/plain", logBuffer);
  });

  server.on("/health", HTTP_GET, [](AsyncWebServerRequest *request) {
    xSemaphoreTake(healthMutex, portMAX_DELAY);
    String out = healthJson;
    xSemaphoreGive(healthMutex);
    request->send(200, "application/json", out);
  });

  server.on("/ota", HTTP_POST, [](AsyncWebServerRequest *request){ //runs once the upload has finished
    if(otaKind == OTA_NONE || otaError != "") {
      logPrint("[E] Update failed: " + (otaError == "" ? String("nothing received") : otaError));
      request->send(500, "text/plain", otaError == "" ? "Nothing was received" : otaError);
    } else {
      logPrint(otaKind == OTA_APP ? F("[I] Firmware accepted, restarting") : F("[I] Filesystem staged, restarting to apply it"));
      request->send(200, "text/plain", otaKind == OTA_APP ? "firmware" : "filesystem");
      otaRebootAt = millis() + 1000;        //long enough for the reply to reach the phone
    }
  }, otaUpload);

  server.on("/otainfo", HTTP_GET, [](AsyncWebServerRequest *request){ //for the update page
    const esp_partition_t *run = esp_ota_get_running_partition();
    const esp_partition_t *next = esp_ota_get_next_update_partition(NULL);
    const esp_partition_t *live = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, "spiffs");
    const esp_partition_t *stage = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "fsstage");
    JsonDocument d;
    d["running"] = run ? run->label : "?";
    d["next"] = next ? next->label : "none";
    d["appSize"] = ESP.getSketchSize();
    d["appSlot"] = run ? run->size : 0;
    d["fsSize"] = live ? live->size : 0;
    d["staging"] = stage != nullptr;
    d["confirmed"] = otaConfirmed;
    d["built"] = String(__DATE__) + " " + __TIME__;
    d["fw"] = BITTENOS_FW;
    d["fwName"] = BITTENOS_FW_NAME;
    //Which release the web pages came from. No file means a USB filesystem flash put them on, from
    //the same source tree as this firmware, so they match it.
    File wv = LittleFS.open("/webver.txt", "r");
    d["web"] = wv ? wv.readString().toInt() : BITTENOS_FW;
    if(wv) wv.close();
    String out;
    serializeJson(d, out);
    request->send(200, "application/json", out);
  });

  //The app updating the web pages one file at a time, so faces and settings are never touched
  server.on("/webfile", HTTP_POST, [](AsyncWebServerRequest *request){
    if(webFileError != "" || !webFileOk) request->send(500, "text/plain", webFileError == "" ? "Nothing was received" : webFileError);
    else request->send(200, "text/plain", "ok");
  }, webFileUpload);

  server.on("/webdone", HTTP_GET, [](AsyncWebServerRequest *request){ //all the files are in: note the release
    if(!request->hasParam("ver")) { request->send(400, "text/plain", "ver?"); return; }
    File f = LittleFS.open("/webver.txt", "w");
    if(!f) { request->send(500, "text/plain", "Couldn't write webver.txt"); return; }
    f.print(request->getParam("ver")->value().toInt());
    f.close();
    logPrint("[I] Web pages updated to release " + request->getParam("ver")->value());
    request->send(200, "text/plain", "ok");
  });

  server.on("/update", HTTP_GET, [](AsyncWebServerRequest *request){ //where ElegantOTA used to live
    request->redirect("/update.html");
  });

  server.onNotFound([](AsyncWebServerRequest *request){request->send(404, "text/plain", "Not found");});
  server.begin();
}

//--------------------------------//Sleep mode
//--------------------------------//Quick phrases
//The homepage builds its scrolling text in JavaScript and posts it, which is fine from a phone but
//no use to a button press with nobody holding a phone. So the mask builds its own: the current
//face's panels stay as the eyes, and the text scrolls along whichever row has the most panels,
//which is the mouth. Same 5x7 font the status screen uses, so it is already in the firmware.
void showPhrase(int slot) {
  if(slot < 0 || slot > 5) return;
  String text = cfg.phrase[slot];
  text.trim();
  if(text == "") {
    logPrint("[E] Quick phrase " + String(slot + 1) + " is empty");
    return;
  }
  if(!visorNow || numOfSegm == 0) return;

  //The mouth row: the panels flagged isMouth, left to right as they are numbered
  int mouth[MATRIXESNUM], mouthCount = 0;
  for(int i = 0; i < numOfSegm && i < MATRIXESNUM; i++) if(visorNow->isMouth[i]) mouth[mouthCount++] = i;
  if(mouthCount == 0) {
    logPrint(F("[E] This face has no mouth panels to scroll text along"));
    return;
  }

  //Text as columns of pixels, a blank column between letters
  const int maxCols = 64 * 6;
  static uint8_t cols[maxCols];
  int colCount = 0;
  for(unsigned int c = 0; c < text.length() && colCount < maxCols - 6; c++) {
    int idx = (uint8_t)text[c] - SCREEN_FONT_FIRST;
    if(idx < 0 || idx >= SCREEN_FONT_COUNT) idx = '?' - SCREEN_FONT_FIRST;
    uint8_t w = pgm_read_byte(&screenFontWidth[idx]);
    for(uint8_t x = 0; x < w; x++) cols[colCount++] = pgm_read_byte(&screenFont[idx][x]);
    cols[colCount++] = 0;
  }

  int width = mouthCount * 8;
  int steps = colCount + width;
  int speed = constrain(cfg.phraseSpeed[slot], 20, 300);
  //Frames are built as JSON because that is what loadAnim() understands; keeping one builder means
  //the phrase path cannot drift away from how faces are loaded.
  String out = "{\"ears\":{\"type\":\"none\"},\"visor\":{\"type\":\"custom\",\"isMouth\":[";
  for(int i = 0; i < numOfSegm; i++) out += (i ? ",false" : "false");   //no speech wobble on the text
  out += "],\"frames\":[";
  for(int s = 0; s < steps; s++) {
    if(s) out += ",";
    out += "{\"timespan\":" + String(speed) + ",\"leds\":[";
    for(int p = 0; p < numOfSegm; p++) {
      if(p) out += ",";
      int at = -1;
      for(int m = 0; m < mouthCount; m++) if(mouth[m] == p) { at = m; break; }
      uint64_t word = 0;
      if(at < 0) {
        word = visorNow->frames[currentVisorFrame].leds[p];   //not the mouth: leave the face as it is
      } else {
        for(int x = 0; x < 8; x++) {
          int t = at * 8 + x + s - width;
          uint8_t col = (t >= 0 && t < colCount) ? cols[t] : 0;
          for(int r = 0; r < 8; r++) if((col >> r) & 1) word |= 1ULL << (r * 8 + x);
        }
      }
      //Padded to 16 digits. Gluing the two halves unpadded dropped the leading zeros of the low
      //word, so any column whose row 3 was dark shifted the whole panel's picture.
      char hex[17];
      snprintf(hex, sizeof(hex), "%08lX%08lX",
               (unsigned long)(word >> 32), (unsigned long)(word & 0xFFFFFFFFUL));
      out += "\"" + String(hex) + "\"";
    }
    out += "]}";
  }
  //Play once then go back to the face that was showing, or loop until something else is picked
  String back = baseFace();
  if(cfg.phraseOnce[slot] && back != "" && back != "POSTAnimLoad")
    out += "],\"then\":\"" + back + "\"}}";
  else out += "]}}";

  xSemaphoreTake(animQueueMutex, portMAX_DELAY);
  postAnimToLoad = out;
  xSemaphoreGive(animQueueMutex);
  logPrint("[I] Quick phrase " + String(slot + 1) + ": " + text);
}

//--------------------------------//What the button does
//Runs on the loop task, so it is free to load faces and touch the panels.

void doButtonAction(const String &action, const String &face, int phraseSlot) {
  if(action == "menu") { menuGesture(); return; }  //the same as tap-then-hold on the side button, even mid-game
  if(dinoActive) { dinoJumpReq = true; return; }   //while a game runs the button jumps, whatever it is set to
  if(deathActive) { deathEnd(); return; }          //a press brings it straight back
  if(slotActive) {                                 //the reels spin on their own: nothing to press,
    if(action == "slotTable") slotTableReq = 0;    //except the switch that put the table up
    else if(slotTable) slotSpinReq = true;         //and at the table any press pulls the lever too
    return;
  }
  if(action == "none" || action == "") return;
  if(action == "nextFace" || action == "prevFace") {
    xSemaphoreTake(animQueueMutex, portMAX_DELAY);   //the web task may be rebuilding the list
    if(totalAnims <= 0) { xSemaphoreGive(animQueueMutex); return; }
    //The faces in the order Settings gives them, minus the skipped ones.
    String cyc[MAX_ANIMS];
    int n = 0;
    String order = ";" + cfg.faceOrder + ";", skip = ";" + cfg.faceSkip + ";";
    for(int pass = 0; pass < 2; pass++) {       //pass 0: named in the order; pass 1: everything else
      if(pass == 0) {
        int from = 1;
        while(from < (int)order.length()) {
          int to = order.indexOf(';', from);
          String nm = order.substring(from, to);
          from = to + 1;
          if(nm.length() == 0 || skip.indexOf(";" + nm + ";") >= 0) continue;
          for(int i = 0; i < totalAnims; i++) if(availAnims[i] == nm) {
            bool dup = false;
            for(int j = 0; j < n; j++) if(cyc[j] == nm) dup = true;
            if(!dup && n < MAX_ANIMS) cyc[n++] = nm;
            break;
          }
        }
      } else {
        for(int i = 0; i < totalAnims && n < MAX_ANIMS; i++) {
          const String &nm = availAnims[i];
          if(order.indexOf(";" + nm + ";") >= 0 || skip.indexOf(";" + nm + ";") >= 0) continue;
          cyc[n++] = nm;
        }
      }
    }
    if(n == 0) { for(int i = 0; i < totalAnims; i++) cyc[n++] = availAnims[i]; }  //all skipped: ignore the skips
    int at = -1;
    for(int i = 0; i < n; i++) if(cyc[i] == currentAnim) { at = i; break; }
    //On a face that is not in the cycle (boop, sleep, a skipped one): Next starts at the top, Previous at the end.
    int to = (action == "nextFace") ? (at < 0 ? 0 : (at + 1) % n)
                                    : (at < 0 ? n - 1 : (at - 1 + n) % n);
    animToLoad = cyc[to];
    for(int i = 0; i < totalAnims; i++) if(availAnims[i] == animToLoad) { btnNum = i; break; }
    String picked = animToLoad;
    xSemaphoreGive(animQueueMutex);
    logPrint("[I] Button: " + picked);
    return;
  }
  if(action == "displays") {
    displayOn = !displayOn;
    displayDirty = true;
    logPrint(displayOn ? F("[I] Button: displays on") : F("[I] Button: displays off"));
    return;
  }
  if(action == "sleep") {
    sleepRequest = sleeping ? -1 : 1;      //loop() does the face change
    logPrint(sleeping ? F("[I] Button: waking") : F("[I] Button: sleeping"));
    return;
  }
  if(action == "face") {
    if(face == "" || !LittleFS.exists("/anims/" + face)) {
      logPrint("[E] Button: no such face, " + face);
      return;
    }
    xSemaphoreTake(animQueueMutex, portMAX_DELAY);
    animToLoad = face;
    xSemaphoreGive(animQueueMutex);
    logPrint("[I] Button: " + face);
    return;
  }
  if(action == "phrase") {
    showPhrase(phraseSlot);
    return;
  }
  if(action == "sound") {                  //played by the phone app's soundboard, not the mask
    if(phraseSlot >= 0 && phraseSlot < SND_SLOTS) sndPlay(phraseSlot);
    return;
  }
  if(action == "shutdown") {               //the fake low-battery death
    deathStartReq = true;
    logPrint(F("[I] Button: low battery (not really)"));
    return;
  }
  if(action == "slots") {                  //the slot machine on the maw
    slotStartReq = true;
    logPrint(F("[I] Button: slot machine"));
    return;
  }
  if(action == "slotTable") {              //the slot machine left out, spun by boops
    slotTableReq = 1;
    logPrint(F("[I] Button: boop to spin"));
    return;
  }
  if(action == "dino") {                   //the dino game; once it runs, any button jumps
    dinoStartReq = true;
    logPrint(F("[I] Button: dino"));
    return;
  }
  if(action == "boot") {                   //play the startup bar and warm-up again
    bootReplayReq = true;
    logPrint(F("[I] Button: boot sequence"));
    return;
  }
  if(action == "screen") {                 //step the status screen to its next page
    screenManualPage++;
    screenCycleAt = millis();              //a manual step restarts the cycle timer
    screenPrevValid = false;               //force a redraw even if the pixels happen to match
    logPrint(F("[I] Button: next screen page"));
    return;
  }
  logPrint("[E] Button: unknown action " + action);
}

//--------------------------------//Fake boot sequence
//A loading bar crawls the maw at startup, then the face snaps in. Built as an animation with a
//"then" the same way quick phrases are, so it goes through loadAnim() like any face rather than
//needing its own drawing path, and hands the mask back on its own when it finishes.
//
//It costs nothing to run alongside the wake-up warm-up: that drives the MAX7219 shutdown and
//intensity registers while this is only picture, so the panels stutter to life revealing a bar
//that is already filling. Nothing needed doing to make the two agree.
//
//Words are written as a padded 16-character hex string, the same as showPhrase() writes them.
//loadAnim() reads them with strtoull, so padding is safe, and without it the leading zeros of the
//low word would be lost.
//Builds and queues the bar. False means there is no bar to show, and the caller lights the panels
//back up. Split in two because the cleanup cannot be reached by jumping past the locals below.
static bool buildBootBar() {
  if(!cfg.bootBarEna || visorType != "MAX72XX") return false;
  if(!visorNow || numOfSegm == 0) return false;

  //The two maws in the order they sit on the face, not the order they are wired. data/visType.txt
  //reads t11;t10;t9;t8;-;-;t5;t4;t3;t2 along the bottom row, so panels 8 and 5 are the ends nearest
  //the nose and the bar grows outward from there on both sides at once. Hardcoded like the nose
  //panels further up, because the firmware never reads visType.txt - the virtual tester does, and
  //this layout was checked against what it draws rather than guessed at.
  struct Strip { uint8_t panel[4]; bool mirrored; };
  static const Strip strips[2] = {
    {{8, 9, 10, 11}, true},   //left maw, nose end first: its columns count right to left
    {{5, 4, 3,  2},  false},  //right maw, nose end first: its columns count left to right
  };
  const int LEN = 32;                      //four panels of eight columns
  for(int t = 0; t < 2; t++)
    for(int k = 0; k < 4; k++)
      if(strips[t].panel[k] >= numOfSegm) return false;  //not this mask's layout: leave startup alone

  //A bar that jumps and pauses reads as something working; one that creeps smoothly reads as an
  //animation of a bar. The last value repeats so the full bar is held a moment before the face.
  static const uint8_t STUT[] = {0,3,3,7,7,7,12,12,16,16,16,16,21,25,25,25,27,27,30,30,30,30};
  const int steps = sizeof(STUT) / sizeof(STUT[0]);
  //The bar runs on its own clock, before the warm-up rather than underneath it, so the two can be
  //tuned separately. Running them together put the bar's most interesting part behind four seconds
  //of stuttering panels and tearing, which read as no bar at all.
  //
  //A frame shorter than about 45 ms is gone before it registers, so below that the bar drops
  //frames instead of shortening them: a short setting gives a coarser bar rather than a longer
  //one. Clamping the span alone made everything under ~990 ms come out at 990 ms, so the bottom
  //third of the setting did nothing at all.
  const int barMs = constrain(cfg.bootBarMs, 300, 8000);
  int span = barMs / steps;
  int skip = 1;                                                 //show every skip'th step of the curve
  if(span < 45) {
    skip = (45 * steps + barMs - 1) / barMs;                    //enough thinning to keep frames visible
    if(skip < 1) skip = 1;
    span = barMs / ((steps + skip - 1) / skip);
  }
  span = constrain(span, 45, 400);

  String out = "{\"ears\":{\"type\":\"none\"},\"visor\":{\"type\":\"custom\",\"isMouth\":[";
  //every flag false: no speech wobble, and mouth bob leaves the bar alone rather than lifting it
  for(int i = 0; i < numOfSegm; i++) out += (i ? ",false" : "false");
  out += "],\"frames\":[";
  bool firstFrame = true;
  for(int s = 0; s < steps; s += skip) {
    if(s + skip >= steps) s = steps - 1;                        //always finish on the full bar
    uint64_t words[MATRIXESNUM];
    for(int i = 0; i < MATRIXESNUM; i++) words[i] = 0;
    for(int t = 0; t < 2; t++) {
      for(int pos = 0; pos < LEN; pos++) {
        uint8_t panel = strips[t].panel[pos / 8];
        uint8_t col = strips[t].mirrored ? (uint8_t)(7 - (pos % 8)) : (uint8_t)(pos % 8);
        words[panel] |= 1ULL << (1 * 8 + col);                //top rail of the frame
        words[panel] |= 1ULL << (6 * 8 + col);                //bottom rail
        if(pos == 0 || pos == LEN - 1)                        //end caps close the frame off
          for(int r = 1; r <= 6; r++) words[panel] |= 1ULL << (r * 8 + col);
        if(pos >= 2 && pos <= STUT[s])                        //the fill, inset a row from each rail
          for(int r = 3; r <= 4; r++) words[panel] |= 1ULL << (r * 8 + col);
      }
    }
    if(!firstFrame) out += ",";
    firstFrame = false;
    out += "{\"timespan\":" + String(span) + ",\"leds\":[";
    for(int p = 0; p < numOfSegm; p++) {
      if(p) out += ",";
      char hex[17];
      snprintf(hex, sizeof(hex), "%08lX%08lX",
               (unsigned long)(words[p] >> 32), (unsigned long)(words[p] & 0xFFFFFFFFUL));
      out += "\"" + String(hex) + "\"";
    }
    out += "]}";
  }
  out += "],\"then\":\"default.json\"}}";   //the face the mask starts on

  xSemaphoreTake(animQueueMutex, portMAX_DELAY);
  postAnimToLoad = out;
  xSemaphoreGive(animQueueMutex);
  bootBarHandover = (cfg.wakeFlickEna && cfg.wakeFlickBoot);    //warm up once the bar has finished
  logPrint("[I] Booting: loading bar over " + String(constrain(cfg.bootBarMs, 300, 8000)) + " ms");
  return true;
}

void showBootBar() {
  if(buildBootBar()) return;
  //No bar after all. The panels were blanked ready for it, so hand them back rather than leave the
  //mask dark, and let the warm-up do the reveal on its own.
  if(bootBarBlanked) {
    bootBarBlanked = false;
    if(visorType == "MAX72XX")
      for(int p = 0; p < MATRIXESNUM; p++) mx.control((uint8_t)p, MD_MAX72XX::SHUTDOWN, MD_MAX72XX::OFF);
    if(cfg.wakeFlickEna && cfg.wakeFlickBoot) bootFlickPending = true;
  }
}

//--------------------------------//Dino game on the maw
//The visor is a 10x3 grid of panel slots with only 14 filled, so there is no continuous strip to
//run along. Each maw is a clean 32x8 run though, so the game plays out on one and is mirrored onto
//the other, which reads as deliberate rather than lopsided. Playfield position 0 is the end nearest
//the nose and 31 is the end nearest the back of the head, matching the loading bar.
//
//Unlike the loading bar this cannot be a prebuilt animation: it reacts to the button every frame.
//So it takes the panels over directly while it runs, and the normal face render is skipped.
uint8_t dinoArcAt = 0;              //0 = on the ground, otherwise how far through the jump
bool dinoJustJumped = false;        //so the first airborne frame is shown rather than skipped past
int8_t dinoCactus[3];               //playfield positions, -1 for an empty slot
unsigned long dinoTickAt = 0, dinoOverAt = 0;
uint16_t dinoStepMs = 90;
int dinoTicks = 0;
String dinoBackTo = "";

//Lift per frame of a jump. The first arc tried was {1,2,3,3,3,3,2,1}, and simulating the rules
//showed it was unfair: a cactus sits inside the dino's box for five consecutive ticks while only
//six frames cleared it, leaving a one tick margin - one correct trigger position, which is the
//pixel-perfect timing that picking the short dino was meant to avoid. Rising straight to 2 and
//holding longer widens that to a real window.
static const uint8_t DINO_ARC[] = {2, 3, 3, 3, 3, 3, 2, 1};
#define DINO_ARC_LEN (sizeof(DINO_ARC) / sizeof(DINO_ARC[0]))
static const char *const DINO_SPRITE[] = {".###", ".#.#", "####", ".#.#"};   //4 wide, 4 tall
#define DINO_W 4
#define DINO_H 4
#define DINO_X 4                    //where the dino stands, in playfield positions
#define DINO_LEN 32                 //four panels of eight columns
//Column 0 of the sprite is only the tail tip, on one row. Colliding against it made the dino four
//wide and cost a tick of jump margin, so the box is the body: columns 1 to 3.
#define DINO_BOX_LO (DINO_X + 1)
#define DINO_BOX_HI (DINO_X + DINO_W - 1)

//The two maws in the order they sit on the face, exactly as the loading bar uses them.
//Shared by everything that draws across the maw: the dino game and the slot machine.
struct MawStrip { uint8_t panel[4]; bool mirrored; };
static const MawStrip mawStrips[2] = {
  {{8, 9, 10, 11}, true},           //left maw, nose end first
  {{5, 4, 3,  2},  false},          //right maw, nose end first
};

static inline uint8_t dinoLift() { return dinoArcAt == 0 ? 0 : DINO_ARC[dinoArcAt - 1]; }

//Draws straight to the panels, the same way setAllVisor() ends, since there is no face to build
static void mawPush(const uint64_t *words) {
  if(visorType != "MAX72XX") return;
  for(int y = 0; y < numOfSegm; y++) {
    for(int i = 0; i < 8; i++) {
      byte row = (words[y] >> (i * 8)) & 0xFF;
      for(int j = 0; j < 8; j++) mx.setPoint(i, j + (y * 8), bitRead(row, j));
    }
  }
  FdisplayVisor = true;
}

static void dinoRender(bool crashed) {
  uint64_t words[MATRIXESNUM];
  for(int i = 0; i < MATRIXESNUM; i++) words[i] = 0;
  //one plot lands on both maws at once, mirrored
  auto plot = [&](int pos, int r) {
    if(pos < 0 || pos >= DINO_LEN || r < 0 || r > 7) return;
    for(int t = 0; t < 2; t++) {
      uint8_t panel = mawStrips[t].panel[pos / 8];
      uint8_t col = mawStrips[t].mirrored ? (uint8_t)(7 - (pos % 8)) : (uint8_t)(pos % 8);
      words[panel] |= 1ULL << (r * 8 + col);
    }
  };
  for(int pos = 0; pos < DINO_LEN; pos++) plot(pos, 7);          //the ground
  uint8_t lift = dinoLift();
  for(int ri = 0; ri < DINO_H; ri++)
    for(int ci = 0; ci < DINO_W; ci++)
      if(DINO_SPRITE[ri][ci] == '#') plot(DINO_X + ci, (7 - DINO_H) + ri - lift);
  for(int c = 0; c < 3; c++) {
    if(dinoCactus[c] < 0) continue;
    for(int ri = 0; ri < 2; ri++) for(int ci = 0; ci < 2; ci++) plot(dinoCactus[c] + ci, 5 + ri);
  }
  if(crashed && ((millis() / 120) % 2)) {                        //flash the wreck before bowing out
    for(int i = 0; i < MATRIXESNUM; i++) words[i] = 0;
    for(int pos = 0; pos < DINO_LEN; pos++) plot(pos, 7);
  }
  mawPush(words);
}

void dinoStart() {
  if(visorType != "MAX72XX" || !visorNow || numOfSegm == 0) return;
  for(int t = 0; t < 2; t++)
    for(int k = 0; k < 4; k++)
      if(mawStrips[t].panel[k] >= numOfSegm) return;            //not this mask's layout
  dinoBackTo = baseFace();
  dinoActive = true;
  dinoArcAt = 0;
  dinoJustJumped = false;
  dinoCactus[0] = DINO_LEN - 1; dinoCactus[1] = -1; dinoCactus[2] = -1;
  dinoScore = 0; dinoTicks = 0;
  dinoStepMs = 90;
  dinoOverAt = 0;
  dinoTickAt = millis();
  logPrint(F("[I] Dino: go"));
}

void dinoEnd() {
  if(!dinoActive) return;
  dinoActive = false;
  dinoOverAt = 0;
  if(dinoScore > cfg.dinoBest) { cfg.dinoBest = dinoScore; cfg.save(); }
  logPrint("[I] Dino: " + String(dinoScore) + " (best " + String(cfg.dinoBest) + ")");
  if(dinoBackTo != "" && dinoBackTo != "POSTAnimLoad") loadAnim(dinoBackTo, "");
  dinoBackTo = "";
  instantReload = true;
}

void dinoStep() {
  if(dinoStartReq) { dinoStartReq = false; if(!dinoActive && !slotActive) dinoStart(); }
  if(dinoStopReq)  { dinoStopReq = false; if(dinoActive) dinoEnd(); }
  if(!dinoActive) { dinoJumpReq = false; return; }
  if(dinoJumpReq) {                                             //only from the ground, no mid-air hops
    dinoJumpReq = false;
    if(dinoArcAt == 0) { dinoArcAt = 1; dinoJustJumped = true; }
  }
  if(dinoOverAt) {                                              //crashed: hold the wreck a moment
    dinoRender(true);
    if(millis() - dinoOverAt > 1200) dinoEnd();
    return;
  }
  if(millis() - dinoTickAt < dinoStepMs) return;
  dinoTickAt = millis();

  if(dinoArcAt) {
    if(dinoJustJumped) dinoJustJumped = false;                  //show frame one before moving on
    else { dinoArcAt++; if(dinoArcAt > DINO_ARC_LEN) dinoArcAt = 0; }
  }
  for(int c = 0; c < 3; c++) if(dinoCactus[c] >= 0) dinoCactus[c]--;
  for(int c = 0; c < 3; c++) if(dinoCactus[c] < -2) dinoCactus[c] = -1;
  //a new one once the last is far enough along, with a random gap so it never settles into a rhythm
  int furthest = -1;
  for(int c = 0; c < 3; c++) if(dinoCactus[c] > furthest) furthest = dinoCactus[c];
  if(furthest < DINO_LEN - 12 - (int)random(0, 8))
    for(int c = 0; c < 3; c++) if(dinoCactus[c] < 0) { dinoCactus[c] = DINO_LEN - 1; break; }

  if(++dinoTicks % 4 == 0) dinoScore++;
  if(dinoStepMs > 45 && dinoTicks % 40 == 0) dinoStepMs -= 5;    //creeps faster the longer you last

  uint8_t lift = dinoLift();
  int dTop = (7 - DINO_H) - lift, dBot = 6 - lift;               //the dino's rows right now
  for(int c = 0; c < 3; c++) {
    if(dinoCactus[c] < 0) continue;
    bool acrossX = (dinoCactus[c] + 1 >= DINO_BOX_LO) && (dinoCactus[c] <= DINO_BOX_HI);
    bool acrossY = (dBot >= 5) && (dTop <= 6);
    if(acrossX && acrossY) { dinoOverAt = millis(); dinoRender(true); return; }
  }
  dinoRender(false);
}

//--------------------------------//Slot machine on the maw
//An easter egg: three reels spin across both maws and stop one after another, left to right. One
//spin in three lands on triple sevens. The wearer cannot see their own face, so the same three
//reels are mirrored onto the inside screen - that is the only way to know whether the person in
//front of you just won.
//
//Reels are drawn from a loop of five symbols, each six wide and six tall, sitting in an eight-row
//cell so there is a one-row gap above and below. The maw window is exactly eight rows, so a reel
//stopped on a whole cell frames its symbol perfectly, and anything in between shows the tail of
//one symbol and the head of the next - which is what makes it read as a spin rather than a
//flicker between pictures.
#define SLOT_SYMS 5
#define SLOT_SPAN (SLOT_SYMS * 8)           //the reel loop, in pixels
#define SLOT_SEVEN 0                        //symbol 0 is the jackpot, so a win is three zeroes

//Six rows a symbol, six bits a row, bit 5 leftmost.
static const uint8_t SLOT_GLYPH[SLOT_SYMS][6] = {
  {0b111111, 0b000010, 0b000100, 0b001100, 0b001000, 0b001000},   //seven
  {0b011110, 0b100001, 0b100001, 0b100001, 0b100001, 0b011110},   //ring
  {0b001100, 0b011110, 0b111111, 0b111111, 0b011110, 0b001100},   //diamond
  {0b100001, 0b010010, 0b001100, 0b001100, 0b010010, 0b100001},   //cross
  {0b111111, 0b111111, 0b000000, 0b000000, 0b111111, 0b111111},   //bars
};

//Where things sit across the 32 columns of a maw: a reel window is eight wide with the six-wide
//symbol centred in it, and a solid divider stands between neighbouring reels.
static const uint8_t SLOT_REEL_X[3] = {2, 13, 24};   //leftmost column of each symbol
static const uint8_t SLOT_DIV_X[2] = {10, 21};

static unsigned long slotNextAt[3], slotStopAt[3], slotDoneAt = 0;
//The panels are quick to write but the screen is a 1024-byte push down a shared I2C bus, about
//30 ms of it. Drawing either one every time round the loop would spend the whole spin talking
//to displays, so each gets its own floor: fast enough that nothing looks stepped, no faster.
static unsigned long slotDrewAt = 0, slotScreenAt = 0;
#define SLOT_MAW_MS 12                 //the maw, comfortably ahead of the fastest reel
#define SLOT_SCREEN_MS 80              //the inside screen, two frames to a blink beat
static uint16_t slotPace[3];               //ms a pixel, climbing as a reel winds down
static int16_t slotLeft[3], slotRun[3];    //pixels left in the wind-down, and how long it is
static bool slotWinding[3], slotStopped[3];
static uint8_t slotTarget[3];
static String slotBackTo = "";

//True while a win is in its dark beat, so the maw and the screen blink together
static inline bool slotBlinkOff() {
  return slotOutcome == 1 && slotDoneAt && ((millis() - slotDoneAt) / 160) % 2 == 1;
}

static void slotRender() {
  uint64_t words[MATRIXESNUM];
  for(int i = 0; i < MATRIXESNUM; i++) words[i] = 0;
  //One plot lands on both maws at once - but not mirrored, which is where this differs from the
  //loading bar and the dino. Those are shapes, and mirroring them about the nose is the point. A
  //seven is not a shape, it has a way round, and mirrored it comes out backwards.
  //
  //visType.txt lists the maw left to right as t11 t10 t9 t8 then t5 t4 t3 t2, and every face in
  //data/anims renders correctly read that way, so that order is right. For a digit to read the
  //same on both maws, the mirrored strip is the one walked from its far end.
  auto plot = [&](int pos, int r) {
    if(pos < 0 || pos >= 32 || r < 0 || r > 7) return;
    for(int t = 0; t < 2; t++) {
      int p = mawStrips[t].mirrored ? (31 - pos) : pos;
      uint8_t panel = mawStrips[t].panel[p / 8];
      uint8_t col = mawStrips[t].mirrored ? (uint8_t)(7 - (p % 8)) : (uint8_t)(p % 8);
      words[panel] |= 1ULL << (r * 8 + col);
    }
  };
  for(int d = 0; d < 2; d++) for(int r = 0; r < 8; r++) plot(SLOT_DIV_X[d], r);
  if(!slotBlinkOff())
    for(int reel = 0; reel < 3; reel++)
      for(int y = 0; y < 8; y++) {
        int sr = (slotPos[reel] + y) % SLOT_SPAN;    //the row of the reel strip showing here
        int cell = sr % 8;
        if(cell < 1 || cell > 6) continue;           //the gap between one symbol and the next
        uint8_t row = SLOT_GLYPH[sr / 8][cell - 1];
        for(int c = 0; c < 6; c++) if((row >> (5 - c)) & 1) plot(SLOT_REEL_X[reel] + c, y);
      }
  mawPush(words);
}

//The wearer's view. Drawn straight into the screen buffer rather than through a designed layout,
//so the egg works on any mask without anyone having to add elements for it in the designer.
static void slotScreen() {
  if(menuOpen) return;                     //the menu has the screen
  if(!cfg.oledEna || !oledInitDone) return;
  memset(screenBuf, 0, 128 * 8);
  auto px = [&](int x, int y) {
    if(x < 0 || x > 127 || y < 0 || y > 63) return;
    screenBuf[(y >> 3) * 128 + x] |= (uint8_t)(1 << (y & 7));
  };
  String cap = (slotOutcome == -2) ? F("BOOP TO SPIN") : (slotOutcome < 0) ? F("SPINNING") :
               (slotOutcome == 1 ? F("TRIPLE SEVENS!") : F("NO LUCK"));
  screenDrawText(screenBuf, cap, (128 - screenTextWidth(cap, 1)) / 2, 2, 1);
  bool dark = slotBlinkOff();
  for(int reel = 0; reel < 3; reel++) {
    const int bx = 8 + reel * 43, by = 14, bw = 26, bh = 34;   //a framed window a symbol at 4x fits
    for(int x = bx; x < bx + bw; x++) { px(x, by); px(x, by + bh - 1); }
    for(int y = by; y < by + bh; y++) { px(bx, y); px(bx + bw - 1, y); }
    if(dark) continue;
    for(int y = 0; y < 8; y++) {
      int sr = (slotPos[reel] + y) % SLOT_SPAN;
      int cell = sr % 8;
      if(cell < 1 || cell > 6) continue;
      uint8_t row = SLOT_GLYPH[sr / 8][cell - 1];
      for(int c = 0; c < 6; c++) {
        if(!((row >> (5 - c)) & 1)) continue;
        for(int sy = 0; sy < 4; sy++)
          for(int sx = 0; sx < 4; sx++) px(bx + 1 + c * 4 + sx, by + 1 + y * 4 + sy);
      }
    }
  }
  if(slotOutcome >= 0 || (slotOutcome == -2 && cfg.slotSpins > 0)) {
    String tally = "won " + String(cfg.slotWins) + " of " + String(cfg.slotSpins);
    screenDrawText(screenBuf, tally, (128 - screenTextWidth(tally, 1)) / 2, 52, 1);
  }
  screenSend(0xFF);
  screenPrevValid = false;                 //the layout has to redraw from scratch afterwards
}

//Pulls the lever: picks where the reels will land and sets them going
static void slotSpin() {
  slotOutcome = -1;
  slotDoneAt = 0;
  //One spin in three is the jackpot. The rest are drawn so they cannot accidentally be three
  //sevens as well, and a third of those are near misses - two sevens and something else - because
  //a machine that only ever loses flatly is a machine nobody watches to the end.
  if(random(0, 3) == 0) {
    slotTarget[0] = slotTarget[1] = slotTarget[2] = SLOT_SEVEN;
  } else if(random(0, 3) == 0) {
    slotTarget[0] = slotTarget[1] = SLOT_SEVEN;
    slotTarget[2] = (uint8_t)random(1, SLOT_SYMS);
  } else {
    do { for(int r = 0; r < 3; r++) slotTarget[r] = (uint8_t)random(0, SLOT_SYMS); }
    while(slotTarget[0] == SLOT_SEVEN && slotTarget[1] == SLOT_SEVEN && slotTarget[2] == SLOT_SEVEN);
  }
  unsigned long now = millis();
  for(int r = 0; r < 3; r++) {
    if(!slotTable) slotPos[r] = (uint8_t)random(0, SLOT_SPAN);  //at the table they start from where they rest
    slotPace[r] = 16;
    slotNextAt[r] = now;
    slotStopAt[r] = now + 400 + r * 250;   //the earliest each may begin winding down
    slotWinding[r] = false;
    slotStopped[r] = false;
    slotLeft[r] = 0;
    slotRun[r] = 1;
  }
  slotDrewAt = 0;
  slotScreenAt = 0;
  cfg.slotSpins++;
  logPrint(F("[I] Slots: spinning"));
}

//backTo is the face to return to, which for a button burst is the one from before the burst.
//table leaves the machine up with its reels still, waiting for a boop, instead of spinning once.
void slotStart(const String &backTo, bool table = false) {
  if(visorType != "MAX72XX" || !visorNow || numOfSegm == 0) return;
  for(int t = 0; t < 2; t++)
    for(int k = 0; k < 4; k++)
      if(mawStrips[t].panel[k] >= numOfSegm) return;           //not this mask's layout
  slotBackTo = (backTo != "") ? backTo : baseFace();
  slotActive = true;
  slotTable = table;
  if(!table) { slotSpin(); return; }
  //Three symbols at rest to look at before anyone has played - anything but the jackpot, which
  //would read as a win nobody earned.
  do { for(int r = 0; r < 3; r++) slotTarget[r] = (uint8_t)random(0, SLOT_SYMS); }
  while(slotTarget[0] == SLOT_SEVEN && slotTarget[1] == SLOT_SEVEN && slotTarget[2] == SLOT_SEVEN);
  for(int r = 0; r < 3; r++) { slotPos[r] = slotTarget[r] * 8; slotStopped[r] = true; }
  slotOutcome = -2;
  slotDoneAt = 0;
  slotSpinReq = false;                     //a boop from before the table was up doesn't count
  slotRender();
  slotScreen();
  slotDrewAt = slotScreenAt = millis();
  logPrint(F("[I] Slots: boop to spin"));
}

void slotEnd() {
  if(!slotActive) return;
  slotActive = false;
  slotTable = false;
  slotSpinReq = false;
  cfg.save();                              //a spin is a deliberate act and rare, unlike a boop
  logPrint("[I] Slots: " + String(slotOutcome == 1 ? "won" : "lost") + ", " +
           String(cfg.slotWins) + " of " + String(cfg.slotSpins));
  if(slotBackTo != "" && slotBackTo != "POSTAnimLoad") loadAnim(slotBackTo, "");
  slotBackTo = "";
  instantReload = true;
  screenPrevValid = false;
}

void slotTick() {
  if(slotStartReq) { slotStartReq = false; if(!slotActive && !dinoActive && !deathActive) slotStart(""); }
  if(slotTableReq >= 0) {
    bool up = slotTableReq == 1;
    slotTableReq = -1;
    if(up && !slotActive && !dinoActive && !deathActive) slotStart("", true);
    else if(!up && slotActive && slotTable) slotEnd();
  }
  if(slotStopReq)  { slotStopReq = false; if(slotActive) slotEnd(); }
  if(!slotActive) return;
  unsigned long now = millis();
  if(slotTable && slotSpinReq) {           //the lever, but only once the last spin has come to rest
    slotSpinReq = false;
    if(slotOutcome == -2 || slotDoneAt) slotSpin();
  }
  if(slotTable && slotOutcome != -1 && (slotOutcome == -2 || now - slotDoneAt > 2200)) {
    //Resting at the table. Nothing moves, but something else could have drawn over the panels or
    //the screen, so both are put back now and then rather than trusted to stay.
    if(now - slotDrewAt >= 1000) { slotDrewAt = now; slotRender(); }
    if(now - slotScreenAt >= 2000) { slotScreenAt = now; slotScreen(); }
    return;
  }
  bool moved = false;
  int resting = 0;
  for(int r = 0; r < 3; r++) {
    if(slotStopped[r]) { resting++; continue; }
    if(now < slotNextAt[r]) continue;
    slotPos[r] = (uint8_t)((slotPos[r] + 1) % SLOT_SPAN);
    moved = true;
    //A reel only begins winding down once the one to its left has come to rest. Timing it by
    //the clock alone does not hold the order: the run-in to a stop is however far the reel
    //happens to be from its symbol, so a short one overtakes a long one and the reels land out
    //of sequence. Waiting on the neighbour makes left-to-right the one thing that cannot drift.
    if(!slotWinding[r] && now >= slotStopAt[r] && (r == 0 || slotStopped[r - 1])) {
      //Spread the slowing down over exactly the pixels left to the target, so the reel eases to
      //a stop on its symbol instead of snapping onto it.
      slotWinding[r] = true;
      int d = ((int)slotTarget[r] * 8 - (int)slotPos[r] + SLOT_SPAN) % SLOT_SPAN;
      if(d < 8) d += SLOT_SPAN;            //too close to be seen slowing: go round once more
      slotRun[r] = d;
      slotLeft[r] = d;
    } else if(slotWinding[r]) {
      slotLeft[r]--;
      if(slotLeft[r] <= 0) {
        slotStopped[r] = true;
        slotPos[r] = slotTarget[r] * 8;
        resting++;
        continue;
      }
      slotPace[r] = (uint16_t)(16 + (28L * (slotRun[r] - slotLeft[r])) / slotRun[r]);
    }
    slotNextAt[r] = now + slotPace[r];
  }
  if(resting == 3 && slotDoneAt == 0) {
    slotDoneAt = now;
    slotOutcome = (slotTarget[0] == SLOT_SEVEN && slotTarget[1] == SLOT_SEVEN &&
                   slotTarget[2] == SLOT_SEVEN) ? 1 : 0;
    if(slotOutcome == 1) cfg.slotWins++;
    if(slotTable) cfg.save();              //the table never ends on its own, so keep the tally now
    logPrint(slotOutcome == 1 ? F("[I] Slots: triple sevens") : F("[I] Slots: no luck"));
    moved = true;
  }
  if(slotDoneAt) {                         //a win blinks, so this has to keep drawing
    if(now - slotDrewAt >= SLOT_MAW_MS) { slotDrewAt = now; slotRender(); }
    if(now - slotScreenAt >= SLOT_SCREEN_MS) { slotScreenAt = now; slotScreen(); }
    if(!slotTable && now - slotDoneAt > (unsigned long)(slotOutcome == 1 ? 2200 : 1300)) slotEnd();
    return;
  }
  if(moved && now - slotDrewAt >= SLOT_MAW_MS) { slotDrewAt = now; slotRender(); }
  if(moved && now - slotScreenAt >= SLOT_SCREEN_MS) { slotScreenAt = now; slotScreen(); }
}

//--------------------------------//Waking up from deep sleep
//Deep sleep leaves all fourteen panels shut down. Rather than handing them back all at once, each
//panel stutters on in its own time, dim and unsteady before it settles, with the picture tearing
//while it does: an old device warming up. Only the MAX7219 shutdown and intensity registers are
//driven, one chip at a time, plus a few throwaway rows the next frame paints over, so the face
//itself is never touched. The chain runs in wiring order rather than the order the panels sit on
//the face, which is exactly why the panels are woken in a random order instead of a sweep.
uint8_t wakeFlickPhase = 0;          //0 = idle, 1 = warming up
unsigned long wakeFlickEnds = 0;     //backstop, so a stuck panel can't hold the mask dark
unsigned long wfNext[MATRIXESNUM];   //when each panel next changes
uint16_t wfStep[MATRIXESNUM];        //each panel's own flicker speed
uint8_t wfLeft[MATRIXESNUM];         //stutters still to come before it settles
bool wfOn[MATRIXESNUM];
unsigned long wfGlitchAt = 0, wfGlitchClear = 0;

void wakeFlickBegin() {
  if(visorType != "MAX72XX" || !cfg.wakeFlickEna) return;
  unsigned long now = millis();
  int win = constrain(cfg.wakeFlickMs, 300, 8000);
  bool tube = (cfg.wakeFlickStyle == "tube");
  uint16_t unit = max(10, win / (tube ? 40 : 18)); //one flicker step: a tube twitches faster and more often
  for(int p = 0; p < MATRIXESNUM; p++) {
    wfOn[p] = false;
    mx.control((uint8_t)p, MD_MAX72XX::SHUTDOWN, MD_MAX72XX::ON);
    wfLeft[p] = tube ? random(5, 13) : random(3, 7);
    wfStep[p] = random(unit, unit * 2);
    wfNext[p] = now + random(0, (long)(win * 0.55f)); //first pop spread over the first half of the window
  }
  mx.control(MD_MAX72XX::INTENSITY, 0);
  displayOn = true;
  displayDirty = false;              //the warm-up owns the panels now
  wakeFlickPhase = 1;
  wakeFlickEnds = now + win + 400;
  wfGlitchAt = now + 60;
  wfGlitchClear = 0;
  logPrint("[I] Waking up: " + cfg.wakeFlickStyle + " warm-up over " + String(win) + " ms");
}

//Everything on and handed back to the normal brightness path. Also used to cut the warm-up short.
void wakeFlickEnd() {
  if(wakeFlickPhase == 0) return;
  for(int p = 0; p < MATRIXESNUM; p++) mx.control((uint8_t)p, MD_MAX72XX::SHUTDOWN, MD_MAX72XX::OFF);
  wakeFlickPhase = 0;
  wfGlitchClear = 0;
  brightnessDirty = true;
  instantReload = true;              //paint the real face over any tearing left behind
}

void wakeFlickStep() {
  if(wakeFlickPhase == 0) return;
  if(visorType != "MAX72XX" || !cfg.wakeFlickEna) { wakeFlickEnd(); return; }
  unsigned long now = millis();
  int target = visorBright();
  bool waiting = false;
  for(int p = 0; p < MATRIXESNUM; p++) {
    if(wfLeft[p] == 0) continue;     //this one has settled
    waiting = true;
    if(now < wfNext[p]) continue;
    wfOn[p] = !wfOn[p];
    if(--wfLeft[p] == 0) wfOn[p] = true; //however the stutter landed, a panel finishes lit
    mx.control((uint8_t)p, MD_MAX72XX::SHUTDOWN, wfOn[p] ? MD_MAX72XX::OFF : MD_MAX72XX::ON);
    if(wfOn[p]) {                    //unsteady while it warms, the real brightness once it settles
      int lvl = (wfLeft[p] == 0) ? target : random(0, target + 1);
      mx.control((uint8_t)p, MD_MAX72XX::INTENSITY, constrain(lvl, 0, 15));
    }
    wfNext[p] = now + random(wfStep[p] / 2, wfStep[p] * 2);
  }
  //Tearing: a few throwaway rows and columns, wiped by the next real frame
  if(cfg.wakeFlickGlitch > 0 && waiting && wfGlitchClear == 0 && now >= wfGlitchAt) {
    int burst = (cfg.wakeFlickGlitch >= 2) ? random(3, 9) : random(1, 4);
    for(int i = 0; i < burst; i++) {
      if(random(0, 2)) {
        mx.setColumn((uint16_t)random(0, MATRIXESNUM * 8), (uint8_t)random(0, 256));
      } else {
        uint8_t d = (uint8_t)random(0, MATRIXESNUM);
        mx.setRow(d, d, (uint8_t)random(0, 8), (uint8_t)random(0, 256));
      }
    }
    mx.control(MD_MAX72XX::UPDATE, MD_MAX72XX::ON);  //push the mess out now; the renderer isn't due yet
    mx.control(MD_MAX72XX::UPDATE, MD_MAX72XX::OFF);
    wfGlitchClear = now + random(30, 110);
  }
  if(wfGlitchClear != 0 && now >= wfGlitchClear) {   //put the picture back over the tearing
    wfGlitchClear = 0;
    wfGlitchAt = now + ((cfg.wakeFlickGlitch >= 2) ? random(70, 260) : random(200, 700));
    //Repaint what is showing rather than setting instantReload. The renderer treats that as
    //"advance a frame", so with tearing on it skipped the startup loading bar forward every
    //cleanup - a couple of dozen times across a long warm-up, which used the whole bar up in
    //about a second and left the face showing before the panels had finished stuttering on.
    if(visorNow && currentVisorFrame < visorNow->numOfFrames) setAllVisor(visorLedsNEW, 0, currentVisorFrame);
  }
  if(!waiting || now > wakeFlickEnds) {
    wakeFlickEnd();
    logPrint(F("[I] Warm-up done"));
  }
}

void setSleeping(bool on) { //loop task only: it loads animations
  if(on == sleeping) return;
  sleeping = on;
  if(on) {
    wakeAnim = baseFace();
    logPrint("[I] Sleeping: " + cfg.aSleep);
    loadAnim(cfg.aSleep,"");
    sleepDeepAt = millis();
    sleepDeepDone = false;
  } else {
    logPrint(F("[I] Woke up"));
    if(wakeAnim != "" && wakeAnim != cfg.aSleep) loadAnim(wakeAnim,"");
    wakeAnim = "";
    if(sleepDeepDone) {                    //deep sleep had switched the panels off: bring them back
      sleepDeepDone = false;
      displayOn = true;
      displayDirty = true;
      wakeFlickBegin();                    //one panel at a time, if the warm-up is switched on
    }
    brightnessDirty = true;
  }
  stillSince = millis();
}

//Sleep goes straight to the sleeping face: no dimming down, no climbing back. This only handles
//the deeper sleep that switches the panels off after a while.
void sleepEaseStep() {
  //Asleep a long time: switch the panels off entirely, if that is switched on
  if(sleeping && cfg.sleepDeepEna && cfg.sleepDeepMins > 0 && !sleepDeepDone && displayOn &&
     millis() - sleepDeepAt >= (unsigned long)cfg.sleepDeepMins * 60000UL) {
    sleepDeepDone = true;
    displayOn = false;
    displayDirty = true;
    logPrint("[I] Deep sleep after " + String(cfg.sleepDeepMins) + " minutes: displays off");
  }
}

//--------------------------------//Setup
void setup() {
  animQueueMutex = xSemaphoreCreateMutex();
  Serial.begin(115200);

  pinMode(animBtn, INPUT_PULLUP);
  pinMode(animBtnGnd, OUTPUT); //the button's other leg
  digitalWrite(animBtnGnd, LOW);
  pinMode(0, INPUT_PULLUP);

  if(boopIs("KY-032")) {
    pinMode(T_in, INPUT_PULLUP);
    pinMode(T_en, OUTPUT);
  } else if ((boopIs("Capac"))) {
    pinMode(T_in, INPUT_PULLDOWN);
  }

  hwBtn.setDebounceTime(50);

  applyStagedFilesystem(); //must come before the mount below: begin(true) would format a half-copied one
  if(!LittleFS.begin(true)) {
    logPrint(F("[E] An Error has occurred while mounting LittleFS! Halting"));
    while(1){};
  }

  if(psramInit() && ESP.getFreePsram() != 0) {
    earsNow  = (AnimNowEars *)  ps_calloc(1, sizeof(AnimNowEars));
    visorNow = (AnimNowVisor *) ps_calloc(1, sizeof(AnimNowVisor));
    logBuffer = (char*) ps_malloc(LOG_BUFFER_SIZE);
    logIndex = 0;
    logBuffer[0] = '\0';
  } else {
    logPrint(F("[E] Could not init PSRAM, either this ESP doesn't have one or is malfunctioning, halting..."));
    while(1){};
  }

  healthMutex = xSemaphoreCreateMutex();
  if(!cfg.load()) {
    logPrint(F("[E] An Error has occurred while loading config file! Loading defaults"));
    cfg.setDefault();
    healthAlert(F("PROBLEM"), F("SETTINGS LOST"), F("DEFAULTS LOADED"),
                F("Settings could not be read, so the defaults were loaded"));
  }
  //Why the last run ended. A crash or a power dip restarts the mask in a second or two, which is
  //easy to miss on a con floor - this is the only trace it leaves.
  switch(esp_reset_reason()) {
    case ESP_RST_BROWNOUT:
      healthAlert(F("RESTARTED"), F("POWER DIPPED"), F("CHECK BATTERY"),
                  F("Restarted because the power dipped: battery low or a cable loose"));
      break;
    case ESP_RST_PANIC:
      healthAlert(F("RESTARTED"), F("AFTER A CRASH"), F(""), F("Restarted after a crash"));
      break;
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT:
      healthAlert(F("RESTARTED"), F("IT FROZE"), F(""), F("Restarted after freezing"));
      break;
    default: break;
  }

  micNoise = (float)cfg.spMin;   //the noise floor measured last time

  adc_oneshot_unit_init_cfg_t init_config = {
    .unit_id = ADC_UNIT_1,
    .ulp_mode = ADC_ULP_MODE_DISABLE,
  };
  ESP_ERROR_CHECK(adc_oneshot_new_unit(&init_config, &adc_handle));
  adc_oneshot_chan_cfg_t channel_config = {
      .atten = ADC_ATTEN_DB_12,
      .bitwidth = ADC_BITWIDTH_12,
  };
  ESP_ERROR_CHECK(adc_oneshot_config_channel(adc_handle, MICpin, &channel_config));

  //After the ADC, so the bit clock takes GPIO 4 back from it rather than the other way round
  if(micIs("I2S")) {
    micI2SReady = micI2SBegin();
    if(!micI2SReady) logPrint(F("[E] Digital mic did not start; check BCLK, DOUT and LRCL"));
  }

  if(visorType == "WS2812") {
    ledController[0] = &FastLED.addLeds<WS2812B, DATA_PIN_VISOR, GRB>(visorLeds, visorLedsNum);
  } else if (visorType == "MAX72XX") {
    mx.begin();
    //Startup runs in order: the loading bar fills, then the warm-up stutters the panels back on to
    //reveal the face. Either way the panels start dark here.
    //
    //They have to. showBootBar() needs the face loaded before it can know which panels are the maw,
    //so setup loads the face first and only then queues the bar - and the loop draws and flushes
    //that face once before it picks the bar up off the queue. Leaving the panels lit meant that one
    //frame showed: a split second of face before the bar appeared. Blanking here and lighting them
    //only when the bar's own frame is in the chips removes it.
    if(cfg.wakeFlickEna && cfg.wakeFlickBoot) bootFlickPending = true;
    if(bootFlickPending || cfg.bootBarEna) {
      for(int p = 0; p < MATRIXESNUM; p++) mx.control((uint8_t)p, MD_MAX72XX::SHUTDOWN, MD_MAX72XX::ON);
      bootBarBlanked = cfg.bootBarEna;     //the bar lights them; without one the warm-up does
      bootBlankAt = millis();
    }
    if(cfg.bootBarEna) bootFlickPending = false;   //armed later, when the bar hands over
  }
  if(earPresent || blushPresent) { //RMT4 2 controller fix
    ledController[1] = &FastLED.addLeds<WS2812B, DATA_PIN_EARS, GRB>(c2Leds, earLedsNum+blushLedsNum);
  }
  /*if(earPresent) {
    ledController[1] = &FastLED.addLeds<WS2812B, DATA_PIN_EARS, GRB>(earLeds, earLedsNum);
  }
  if(blushPresent) {
    ledController[2] = &FastLED.addLeds<WS2812B, DATA_PIN_BLUSH, RGB>(blushLeds, blushLedsNum);
  }*/
  //The strip is clocked out by hand rather than by FastLED, so no controller is added for it.
  //Just the one pin now that the wire has been traced; /strip?pin=N moves it, 255 drives them all.
  stripCtl = &FastLED.addLeds<WS2812B, STRIP_FASTLED_PIN, GRB>(stripLeds, STRIP_MAX);
  pinMode(stripPin, OUTPUT);
  digitalWrite(stripPin, LOW);
  stripMask = 1UL << stripPin;
  stripReady = true;
  logPrint(String(F("[I] Cheek strip: ")) + String(cfg.stripNum) + F(" LEDs on GPIO ") + String(stripPin) +
           F(", driver ") + (stripDrv ? F("hand-timed") : F("FastLED/RMT")) +
           (cfg.stripEna ? F("") : F(" (switched off)")));
  FastLED.setCorrection(TypicalPixelString);
  FastLED.setDither(0);

  startWiFiWeb();

  getFilesFunc();
  if(cfg.bleEna || cfg.phoneEna) { //you can disable BLE in config
    if(!startBLE()) {
      logPrint(F("[E] An Error has occurred while starting BLE!"));
    }
  }

  //I2C things
  Wire.setPins(I2C_SDA, I2C_SCL);
  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(400000); //100k = 113ms; 400k = 33ms; (800k = 20ms; 1mhz / 2mhz = 17ms = breaks apds)

  tiltInitDone = imuBegin(); //set up even with tilt off, so the calibration Read buttons work
  logPrint(tiltInitDone ? F("[I] BMI270 ready") : F("[E] BMI270 not found on I2C (0x68/0x69)"));

  if(screenLoadLayout()) logPrint("[I] Screen layout loaded, " + String(screenElementCount()) + " elements on " +
                                  String(screenPageCount()) + " page" + (screenPageCount() == 1 ? "" : "s"));
  else logPrint(F("[I] No screen layout: using the original screen"));

  oledLockInit();
  if(cfg.oledEna) {
    if(!oled.init(oledAddr,cfg.bOled,INApresent)) {
      //Left switched on: this used to turn the setting off, and the next save of anything made that
      //stick, so a screen that missed one start stayed off for good. The loop retries it instead.
      logPrint(F("[E] An Error has occurred while initializing SSD1306!"));
    } else {
      oledInitDone = true;
      oled.setFlip(cfg.oledFlip);
      oled.speak(false);
      oled.writeSet(1);
    }
  }
  screenTaskStart();                     //even with the screen off: it may be switched on later

  if(INApresent && oledInitDone) {
    if(!ina219.begin()) {
      logPrint(F("[E] An Error has occurred while initializing INA219 chip!"));
      INApresent = false;
    } else {
      ina219.setCalibration_16V_8A();
    }
  }

  if(boopIsApds()) { //set up even with boop off, so the boop reading can be checked while calibrating
    ToFInitDone = boopSensorStart();
    logPrint(ToFInitDone ? F("[I] Boop sensor ready") : F("[E] Boop sensor not found on I2C (0x39)"));
  } else if (boopIs("VL53L1X") && cfg.boopEna) {
    Wire.beginTransmission(0x29);
    if(Wire.endTransmission() != 0) {
      cfg.boopEna = false;
      logPrint(F("[E] An Error has occurred while finding VL53L1X chip!"));
    } else {
      if(!vl53.begin()) {
        cfg.boopEna = false;
        logPrint(F("[E] An Error has occurred while initializing VL53L1X chip!"));
      } else {
        if (!vl53.startRanging()) {
          cfg.boopEna = false;
          logPrint(F("[E] An Error has occurred while starting ranging with VL53L1X chip!"));
        } else {
          ToFInitDone = true;
          vl53.setTimingBudget(50);
        }
      }
    }
  }
  
  while(millis()<2000) {yield();} //2s delay for the anim to load properly (idk why but it doesnt without this or with 1s)
  loadAnim("default.json","");
  showBootBar();   //a loading bar first, if that is switched on; it hands back to the face itself

  logPrint("[I] Free heap: "+String(ESP.getFreeHeap()));
  logPrint("[I] Free PSRAM: "+String(ESP.getFreePsram()));
}

//--------------------------------//Loop vars
bool FdisplayVisor = false, FdisplayBlush = false, FdisplayEar = false, boopRea = false, remoteSign = false, speaking = true;
float zAx,yAx,finalMicAvg; //the envelope follower and its averaging array went with peak-to-peak sampling
int boopRead, startIndex = 1, micVolume, btnNum = 0, currFade = 1;
unsigned long lastMillsEars = 0, lastMillsVisor = 0, lastMillsTilt = 0, laskSpeakCheck = 0, lastMillsBoop = 0, lastFLED = 0, vaStatLast = 0, btnPressTime = 0, tiltChange = 0, check0button = 0, looptime = 0, fadeTime = 0, laskSpeakAnim = 0, lastBoopCheck = 0;
bool btnHeld = false, btnLongDone = false; //button: held down now / hold action already fired
//Double press: a single press has to wait this long to see whether a second one is coming. Only
//waited when Double press is actually set to something, so the button stays instant otherwise.
#define BTN_DOUBLE_MS 260
bool btnWaitingSingle = false;
unsigned long btnFirstRelease = 0;
//Tap, then press and hold: the menu gesture. Nothing the button does already starts that way - a
//hold on its own is still the hold, a quick double is still the double - so it never gets in the
//way. If the tap had already done its single-press job (a new face), that is put back.
#define BTN_TAPHOLD_GAP 400               //the second press has to come this soon after the tap
#define BTN_TAPHOLD_MS 600                //and be held this long
bool btnTapHold = false;
unsigned long btnLastRelease = 0, btnTapAt = 0, btnTapRel = 0;
String btnTapFace; bool btnTapDisplay = true;
static void btnTapNote() {
  if(dinoActive || slotActive || deathActive) { btnTapAt = 0; return; }   //the press went to the game: nothing to put back
  btnTapAt = millis(); btnTapFace = baseFace(); btnTapDisplay = displayOn; }
static void btnTapUndo() {
  if(!btnTapAt || btnTapAt < btnTapRel) return;   //only the gesture's own tap is put back, never an earlier press
  btnTapAt = 0;
  const String &a = cfg.btnShort;
  if(a == "nextFace" || a == "prevFace" || a == "face") {
    xSemaphoreTake(animQueueMutex, portMAX_DELAY);
    animToLoad = btnTapFace;
    xSemaphoreGive(animQueueMutex);
  } else if(a == "displays" && displayOn != btnTapDisplay) { displayOn = btnTapDisplay; displayDirty = true; }
}
unsigned long lastImuRetry = 0, lastApdsRetry = 0; //sensor not found yet: when it was last looked for
unsigned long lastOledRetry = 0, lastMicRetry = 0, lastHealthAt = 0, micWantedSince = 0;

//How the mouth moves with your voice, chosen by Mouth movement in Settings:
//  flap   - upstream's. The mouth opens by one pixel and volume only decides how far along the
//           mouth that opening spreads, so every volume ends up looking much the same.
//  shapes - the mouth opens further the louder you are, in four steps, and each step reaches a
//           different way along the mouth. A mumble barely parts it; a shout opens it wide.
uint8_t mouthBand = 0;              //0 closed, 3 widest
unsigned long mouthBandAt = 0;

//Blinks, chosen by Blinks in Settings:
//  face  - leave the face alone: most of these faces are animations that blink themselves
//  blink - the mask does the blinking, at random intervals, and holds the face on its resting frame
//          so its own blink cannot fire as well and stutter against this one
//  still - hold the resting frame and never blink
//A face can say for itself whether the mask may blink it, with the tick box in the face designer.
//Faces drawn before that existed say nothing, so those are judged by their frame timings instead:
//"a long look plus a short blink" can be held, while a face whose frames all run the same length is
//a real animation (confused, heart, angry) and freezing it would throw the whole thing away.
uint8_t blinkStep = 0;              //0 open, 3 nearly shut
unsigned long blinkStepAt = 0, nextBlinkAt = 0;
int blinkRestFrame = 0;             //the long "eyes open" frame
bool blinkFaceEligible = false;
bool blinkPaired = false;           //this blink is the second of a quick pair, so don't pair again
String blinkCachedAnim = "";
//Per step of the close and open. Six steps, so a blink takes about 450 ms - the same as the blink
//the default face draws for itself (five frames at 90 ms), so the mask's blink and a face's own
//read as the same gesture rather than one of them looking like a twitch.
#define BLINK_STEP_MS 75

//Works out, once per face, whether it is a long look plus a short blink, and which frame the look is
void blinkCheckFace() {
  blinkCachedAnim = currentAnim;
  blinkFaceEligible = false;
  blinkRestFrame = 0;
  if(!visorNow || visorNow->numOfFrames < 1) return;
  int longest = 0, second = 0, longestIdx = 0;
  bool toldByFace = visorNow->saysBlink;
  if(toldByFace && !visorNow->canBlink) return;   //the face says no: leave it entirely alone
  for(int i = 0; i < visorNow->numOfFrames; i++) {
    int t = visorNow->frames[i].timespan;
    if(t > longest) { second = longest; longest = t; longestIdx = i; }
    else if(t > second) second = t;
  }
  blinkRestFrame = longestIdx;
  //The face's own say overrides the guess; otherwise one frame at least three times any other means
  //a still face with a blink tacked on the end.
  blinkFaceEligible = toldByFace ? true
                                 : ((visorNow->numOfFrames == 1) || (second > 0 && longest >= second * 3));
}

bool blinkHoldsFace() {
  if(cfg.blinkMode == "face") return false;
  if(currentAnim != blinkCachedAnim) blinkCheckFace();
  return blinkFaceEligible;
}

void dynamicSpeak(uint64_t *leds, bool isMouth[MATRIXESNUM], int volume) {
  int mouthIndexes[MATRIXESNUM];
  int mouthCount = 0;
  for (int i = 0; i < MATRIXESNUM; i++) { // collect true (mouth) indexes
    if (isMouth[i]) {
      mouthIndexes[mouthCount++] = i;
    }
  }
  int half = mouthCount / 2;
  if (half <= 0) return;

  if (cfg.mouthMode == "shapes") {
    uint8_t want = volume >= 70 ? 3 : volume >= 40 ? 2 : volume >= 15 ? 1 : 0;
    //Open straight away, close after a moment: speech dips between syllables, and snapping shut on
    //every dip is what makes a mouth look like it is chattering rather than talking.
    if (want > mouthBand) { mouthBand = want; mouthBandAt = millis(); }
    else if (want < mouthBand && millis() - mouthBandAt >= 90) { mouthBand = want; mouthBandAt = millis(); }
    if (mouthBand == 0) return;
    static const uint8_t openBy[4] = {0, 1, 2, 3};      //pixels the mouth opens
    static const uint8_t reachPct[4] = {0, 55, 80, 100}; //how far along the mouth it reaches
    int reach = (half * 8 * reachPct[mouthBand]) / 100;
    for (int i = 0; i < half; i++) {
      int x = reach - (i * 8);
      if (x <= 0) continue;
      x = constrain(x, 0, 8);
      int leftIndex  = mouthIndexes[half - 1 - i];
      int rightIndex = mouthIndexes[half + i];
      leds[leftIndex]  = speakMatrixGrow(leds[leftIndex],  x, true,  openBy[mouthBand]);
      leds[rightIndex] = speakMatrixGrow(leds[rightIndex], x, false, openBy[mouthBand]);
    }
    return;
  }

  for (int i = 0; i < half; i++) {
    int x = map(volume, 0, 100, 0, half * 8) - (i * 8);
    int leftIndex  = mouthIndexes[half - 1 - i];
    int rightIndex = mouthIndexes[half + i];
    if (x > 0) {
      x = constrain(x, 0, 8);
      leds[leftIndex]  = speakMatrix(leds[leftIndex],  x, true);
      leds[rightIndex] = speakMatrix(leds[rightIndex], x, false);
    }
  }
}

//3x5 digits for the boop counter, one bit per pixel, top row first
const uint8_t boopDigits[10][5] = {
  {0b111,0b101,0b101,0b101,0b111}, {0b010,0b110,0b010,0b010,0b111},
  {0b111,0b001,0b111,0b100,0b111}, {0b111,0b001,0b111,0b001,0b111},
  {0b101,0b101,0b111,0b001,0b001}, {0b111,0b100,0b111,0b001,0b111},
  {0b111,0b100,0b111,0b101,0b111}, {0b111,0b001,0b001,0b001,0b001},
  {0b111,0b101,0b111,0b101,0b111}, {0b111,0b101,0b111,0b001,0b111},
};

//The number as a strip of pixel columns, three wide a digit with a blank between, most significant
//first. Bit r of a column is row r. Returns how many columns were written.
#define BOOP_MAXCOLS 24                         //five digits is 19, so this is room to spare
static int boopNumberCols(int value, uint8_t *cols) {
  int digits[5], n = 0;
  if(value <= 0) digits[n++] = 0;
  else { int v = value; while(v > 0 && n < 5) { digits[n++] = v % 10; v /= 10; } }
  int used = 0;
  for(int i = n - 1; i >= 0 && used < BOOP_MAXCOLS; i--) {
    for(int c = 0; c < 3 && used < BOOP_MAXCOLS; c++) {
      uint8_t col = 0;
      for(int r = 0; r < 5; r++) if((boopDigits[digits[i]][r] >> (2 - c)) & 1) col |= 1 << r;
      cols[used++] = col;
    }
    if(i > 0 && used < BOOP_MAXCOLS) cols[used++] = 0;   //a blank column between digits
  }
  return used;
}

//How the number pops. Each stage runs until that many ms after the boop: kind 0 is a bar of
//that width, kind 1 the digits lifted by that many rows. It squeezes open, overshoots high,
//bounces low, settles, then collapses back out again.
struct BoopStage { uint16_t until; uint8_t kind; int8_t amount; };
const BoopStage boopStages[] = {
  {  60, 0, 2}, { 110, 0, 4}, { 160, 0, 6},     //a dot widening into a bar
  { 220, 1, 1}, { 280, 1, -1}, { 340, 1, 0},    //digits: overshoot, bounce, land
  {1200, 1, 0},                                 //sitting there to be read
  {1270, 1, 1}, {1330, 0, 6}, {1390, 0, 2},     //lift, collapse, gone
};
#define boopStageCount (sizeof(boopStages) / sizeof(boopStages[0]))

int boopNumberWidth(int value) {                //how many columns that number needs
  uint8_t cols[BOOP_MAXCOLS];
  return boopNumberCols(value, cols);
}

//How far along the number has scrolled, in columns. A number that fits the panel never moves. One
//that does not sits still a moment, walks left far enough to show its end, and sits again - the way
//an mp3 player shows a title too long for its screen. The window is the stage the number already
//spends being read, from boopStages: index 5 ends at 340 ms and the long hold ends at 1200 ms.
int boopScrollOffset(unsigned long dt, int value) {
  int travel = boopNumberWidth(value) - 8;
  if(travel <= 0) return 0;                     //it fits: nothing to scroll
  const unsigned long from = boopStages[5].until, to = boopStages[6].until;
  if(dt <= from) return 0;
  if(dt >= to) return travel;
  float t = (float)(dt - from) / (float)(to - from);      //0 to 1 across the hold
  const float pause = 0.25f;                    //still at each end, moving through the middle
  if(t <= pause) return 0;
  if(t >= 1.0f - pause) return travel;
  return (int)(((t - pause) / (1.0f - 2 * pause)) * travel + 0.5f);
}

uint64_t boopDigitsWord(int value, int lift, int xoff) { //row r, column c sits at bit r*8+c
  uint8_t cols[BOOP_MAXCOLS];
  int n = boopNumberCols(value, cols);
  int x0 = (n <= 8) ? (8 - n) / 2 : -xoff;      //centred while it fits, scrolled once it does not
  uint64_t w = 0;
  for(int c = 0; c < n; c++) {
    int x = x0 + c;
    if(x < 0 || x > 7) continue;                //outside the panel: clipped by the window
    for(int r = 0; r < 5; r++) {
      if(!((cols[c] >> r) & 1)) continue;
      int y = 1 + r - lift;
      if(y < 0 || y > 7) continue;
      w |= 1ULL << (y * 8 + x);
    }
  }
  return w;
}

uint64_t boopBarWord(int width) { //a centred bar, two rows tall - the number squeezing in and out
  uint64_t w = 0;
  int x0 = (8 - width) / 2;
  for(int r = 3; r <= 4; r++)
    for(int c = x0; c < x0 + width; c++)
      w |= 1ULL << (r * 8 + c);
  return w;
}

int boopPhase() { //which stage of the pop we're in, -1 for nothing showing
  if(!cfg.boopCountEna || boopShownAt == 0) return -1;
  unsigned long dt = millis() - boopShownAt;
  for(uint8_t i = 0; i < boopStageCount; i++) {
    if(dt < boopStages[i].until) return i;
  }
  return -1;
}

//When the last few boops landed, so a flurry of them can be told from an occasional one. A ring
//buffer rather than a counter, because the rule is "this many inside this long" - a counter would
//need resetting on a timer and would lose boops either side of the reset.
unsigned long sassTimes[SASS_HISTORY];
uint8_t sassHead = 0, sassFilled = 0;   //how many slots hold a real time, so no sentinel is needed

void countBoop() { //the boop landed: count it, but don't show anything yet
  stripBoopAt = millis();     //and the cheeks go pink, if the strip is fitted and set to
  stripBoopHeld = true;
  cfg.boopCount++;
  boopCountDirty = true;      //saved from loop() a while later, not on every boop
  sassTimes[sassHead] = millis();
  sassHead = (sassHead + 1) % SASS_HISTORY;
  if(sassFilled < SASS_HISTORY) sassFilled++;
  logPrint("[I] Boop #" + String(cfg.boopCount));
  if(slotTable) slotSpinReq = true;  //boop to spin: the boop is the lever
}

//Enough boops inside the window to have earned a look. Clears the history when it fires, so a long
//flurry gets the face every sassBoops boops rather than on every one after the first - the ordinary
//boop face comes back in between, which is what makes the sass read as a reaction.
static bool boopIsSassy() {
  if(cfg.sassBoops < 2 || cfg.sassSecs <= 0 || cfg.aSass == "") return false;
  unsigned long now = millis(), window = (unsigned long)cfg.sassSecs * 1000UL;
  int within = 0;
  //Counting filled slots rather than testing for a zero timestamp: millis() really is 0 for the
  //first millisecond after boot, and a sentinel would quietly drop that boop.
  for(int i = 0; i < sassFilled; i++)
    if(now - sassTimes[i] <= window) within++;
  if(within < cfg.sassBoops) return false;
  sassHead = 0;
  sassFilled = 0;
  return true;
}

//Every so many boops, a special face instead of the usual one. countBoop() has already counted this
//boop by the time this is asked, so the hundredth boop is the one that celebrates. A milestone
//outranks the sass: it comes round far less often, so it would be a shame to lose one to a flurry.
String boopFaceNow() {
  if(cfg.boopMilestone > 0 && cfg.aMilestone != "" && (cfg.boopCount % cfg.boopMilestone) == 0) {
    logPrint("[I] Boop #" + String(cfg.boopCount) + " is a milestone: " + cfg.aMilestone);
    milestoneBoop = true;
    return cfg.aMilestone;
  }
  milestoneBoop = false;
  if(boopIsSassy()) {
    logPrint("[I] " + String(cfg.sassBoops) + " boops in " + String(cfg.sassSecs) + "s: " + cfg.aSass);
    return cfg.aSass;
  }
  return cfg.aBoop;
}

//The paw has gone. Still leaning: back to the tilt face. Otherwise the face from before the boop,
//which a lean that ended during the boop has already set to the face from before the lean.
void boopBackFace() {
  loadAnim(wasTilt ? tiltFace : boopoldanim, "");
}

//The lean is over. Mid-boop the boop face stays, and the boop ends on the face from before the lean.
void tiltEnd() {
  logPrint(F("[I] Tilt: back to neutral"));
  wasTilt = false;
  if(booping) boopoldanim = oldanim;
  else loadAnim(oldanim,"");
}

void endBoop() { //the paw has gone: now pop the total up, over the face the boop face left behind
  boopShownAt = millis();
  //The blush starts fading from here when it is set to follow the paw, so restart its clock: the
  //hold is however long the boop lasted, and stripBlushMs is only the tail after it lifts.
  if(stripBoopHeld && cfg.stripBlushHold) stripBoopAt = millis();
  stripBoopHeld = false;
}

//--------------------------------//Rave mode
//The mic drives a visualiser on the maw: a VU bar or a spectrum. Only the maw changes - eyes, nose,
//blinks, the boop counter and transitions carry on underneath - so it is drawn in setAllVisor()
//beside speech and mouth bob rather than taking the panels over the way the dino and the slots do.
//
//Both looks go through the same treatment: a floor that follows the room, a peak that jumps up
//with a loud moment and sinks back slowly, and a curve shaped like hearing. Without it nothing
//works. Music measured peak to peak sits near the bottom of its range almost all the time and
//spikes once a beat, so a bar scaled straight off it lies dead and twitches. And this mask's room
//measures a swing of 0, so a gain keen enough to wake a quiet bar also wakes silence; GATE and
//the minimum peaks are what keep a quiet room dark.
//
//Every number below was checked in simulation against these raw counts before it was written:
//silence dark in both modes, quiet talking showing, music filling the maw, bass at the nose.
#define RAVE_FRAME_MS 33                  //30 frames a second
#define RAVE_FFT 512                      //32 ms of audio, 31.25 Hz a bin: steadier than 256 was
#define RAVE_FFT_NORM (256.0f / RAVE_FFT) //keeps every level below in the units they were tuned in
#define RAVE_BANDS 16                     //one column each with a blank between: 32 wide
#define RAVE_GATE 4.0f                    //counts of swing that never count as sound
#define RAVE_VU_MIN_PEAK 60.0f
#define RAVE_SPEC_MIN_PEAK 1500.0f
//How far the peak sinks back each frame: a second and a half to halve. It used to be a third of a
//second (0.94), which had the gain climbing straight back after every hit, so the gaps between
//beats were scaled up to look as big as the beats themselves and the whole maw read flat.
#define RAVE_FALL 0.985f
//The VU bar's curve. It was 0.5, which with the quick peak had the bar at full width 38% of the
//time on the 2026-12-05 rave recording; 0.75 with the slower peak is 13%, and it moves 40% more.
#define RAVE_CURVE 0.75f
#define RAVE_SPEC_SHARE 0.03f             //a band's scale never drops below this much of the loudest's
#define RAVE_SPEC_BAND_MIN 600.0f         //nor below this: what keeps a quiet room's hiss off the maw
#define RAVE_SPEC_LIFT 2.2f               //back up to height after the shared part and the blend
#define RAVE_SPEC_ATTACK 0.65f            //a rise takes two or three frames to land, not one
#define RAVE_SPEC_BLEND 0.4f              //how much of each column comes from its two neighbours
//The bass thump: a kick is the bottom three bands jumping well over their own recent level. It adds
//a punch out of the nose, strongest there and gone by RAVE_THUMP_REACH columns out, fading fast.
#define RAVE_KICK_RATIO 1.5f              //this many times the recent bass level
#define RAVE_KICK_GAP 6                   //frames before another kick can count (200 ms)
#define RAVE_THUMP_ROWS 3.5f
#define RAVE_THUMP_REACH 5.0f
#define RAVE_THUMP_FALL 0.7f              //each frame it keeps this much: gone in about a tenth of a second
//No bar sits pinned at the top: after this many frames at full height it is held to RAVE_TOP_CAP,
//and stays held there for as long as the sound keeps it that tall, then RAVE_TOP_REST frames more.
//A held bass note still stands tall the whole time it holds; it just never sits on the top row.
#define RAVE_TOP_HOLD 4                   //~150 ms
#define RAVE_TOP_REST 8
#define RAVE_TOP_CAP (6.5f / 8.0f)
//A spectrum bar jumps up at once and then slides down at a steady speed, like a hardware equaliser:
//this many rows of eight a frame, so a full bar drains in about a third of a second. Letting it fall
//by a share of its height instead (0.6 a frame) made it blink out between hits, and on the panels
//that read as jumpy. Chosen by eye against the rave recording.
#define RAVE_SPEC_DROP (0.85f / 8.0f)
static float raveSmooth[RAVE_BANDS], raveBassAvg = 0, raveBassPrev = 0, raveThump = 0;
static uint8_t raveHigh[RAVE_BANDS], raveTired[RAVE_BANDS], raveKickGap = 99;
//How much of what every band shares right now is taken off each. Next to the speakers the mic
//overloads, and an overloaded mic hears every pitch at once: the maw became a flat block four rows
//high (seen on video, 2026-12). Taking off the shared part leaves the bands that stand out, so it
//keeps its peaks and gaps. Simulated on that night's sound: a quarter of the maw lit far away,
//close up and overloaded alike, where it had been half.
#define RAVE_SPEC_SHARED 0.6f
//Log spaced, at least one bin a band, from 62 Hz to 3.75 kHz. Bin 0 is the DC offset and is skipped.
//It used to reach 8 kHz, but at a real rave (2026-12-05) the mask's mic, behind the fur, heard
//nearly nothing over about 1 kHz: the ear half of the maw sat at one dot all night.
//In 62.5 Hz steps, whatever RAVE_FFT is, so the tilt below stays as tuned; the bins are scaled to it.
static const uint8_t RAVE_EDGES[RAVE_BANDS + 1] = {1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 15, 19, 24, 30, 38, 48, 60};
#define RAVE_BIN(e) ((int)((e) / RAVE_FFT_NORM + 0.5f))
int raveSwingIn = 0;                      //the newest peak-to-peak window, from the speech block
static float raveVuFloor = -1, raveVuPeak = 0, raveLevel = 0, raveHold = 0;
static float raveBandFloor[RAVE_BANDS], raveBand[RAVE_BANDS], raveSpecPeak = 0, raveBandPeak[RAVE_BANDS];
//What the mic heard this session, logged when rave mode stops: enough to tune it from, without video
static uint32_t raveStatFrames = 0, raveStatFull = 0, raveStatSum[RAVE_BANDS];
static float raveHann[RAVE_FFT], raveTilt[RAVE_BANDS];
static bool raveTablesReady = false, raveScreenDrawn = false;
static unsigned long raveLastFrame = 0;

//WS2812B by hand: 800 kHz, a 1.25 us slot per bit, held high 0.4 us for a nought and 0.8 us for a
//one, counted off the CPU cycle counter at 240 MHz. FastLED's RMT path never drove this pin at all,
//so nothing of it is used here but the CRGB struct and scale8.
//
//Interrupts are off for the burst. A pause longer than about 50 us mid-frame latches the strip early
//and the rest of the frame lands on the wrong LEDs. Ten LEDs is 240 bits, about 300 us, which is
//short enough not to trouble WiFi on the other core.
//IRAM_ATTR is the whole point of splitting this out. Left in flash, a cache miss between raising
//the pin and dropping it stretches that bit well past the 0.4/0.8 us the LED will accept, the chip
//reads a nought as a one, and the rest of the frame lands on the wrong LEDs - which looks exactly
//like random bright flashes. In IRAM there is nothing to miss.
static void IRAM_ATTR stripBlast(const uint8_t *buf, uint16_t len, uint32_t mask) {
  const uint32_t T0H = 96;                         //0.40 us at 240 MHz
  const uint32_t T1H = 192;                        //0.80 us
  const uint32_t TOT = 300;                        //1.25 us, the whole slot
  portDISABLE_INTERRUPTS();
  for(uint16_t i = 0; i < len; i++) {
    uint8_t b = buf[i];
    for(uint8_t bit = 0; bit < 8; bit++, b <<= 1) {
      uint32_t high = (b & 0x80) ? T1H : T0H;
      uint32_t start = esp_cpu_get_cycle_count();
      GPIO.out_w1ts = mask;
      while(esp_cpu_get_cycle_count() - start < high) {}
      GPIO.out_w1tc = mask;
      while(esp_cpu_get_cycle_count() - start < TOT) {}
    }
  }
  portENABLE_INTERRUPTS();
}

//FastLED hands the frame to the RMT peripheral, which clocks it out in hardware - nothing the CPU
//does afterwards can stretch a pulse. It can only drive the pin it was compiled for, so the
//hand-timed path still covers any other pin while the wiring is being moved about.
static uint8_t stripCtlLen = 0;      //how many LEDs the controller is currently set to clock out

static void stripShow(uint8_t n, uint8_t bri) {
  if(stripDrv == 0 && stripCtl && stripMask == (1UL << STRIP_FASTLED_PIN)) {
    //Registered at STRIP_MAX so the count can change without a reflash - but clocking 64 LEDs when
    //20 are fitted costs about 1.9 ms a frame instead of 0.6 ms, and that is time the panels want.
    if(n != stripCtlLen) { stripCtl->setLeds(stripLeds, n); stripCtlLen = n; }
    stripCtl->showLeds(bri);
    return;
  }
  for(uint8_t i = 0; i < n; i++) {                 //green, red, blue on the wire
    stripBytes[i * 3 + 0] = scale8(stripLeds[i].g, bri);
    stripBytes[i * 3 + 1] = scale8(stripLeds[i].r, bri);
    stripBytes[i * 3 + 2] = scale8(stripLeds[i].b, bri);
  }
  stripBlast(stripBytes, (uint16_t)n * 3, stripMask);
}

static uint8_t stripFitted() { return (uint8_t)constrain(cfg.stripNum, 0, STRIP_MAX); }

//How many LEDs are on each side. The split is where the chain crosses from one side to the other.
static int stripSideLen(uint8_t side) {
  int n = stripFitted(), split = constrain(cfg.stripSplit, 0, n);
  return side ? n - split : split;
}

//Logical position -> the LED that actually is. i counts from the NOSE end out towards the ear, so
//every effect can be written once and come out symmetrical, whichever way the chain was laid.
static int stripIdx(uint8_t side, int i) {
  int n = stripFitted(), split = constrain(cfg.stripSplit, 0, n);
  int base = side ? split : 0, len = side ? n - split : split;
  if(i < 0 || i >= len) return -1;
  return base + ((side ? cfg.stripRevB : cfg.stripRevA) ? len - 1 - i : i);
}

static void stripSet(uint8_t side, int i, const CRGB &c) {
  int k = stripIdx(side, i);
  if(k >= 0 && k < STRIP_MAX) stripLeds[k] = c;
}

static void stripAdd(uint8_t side, int i, const CRGB &c) {   //keeps whichever channel is brighter
  int k = stripIdx(side, i);
  if(k >= 0 && k < STRIP_MAX) stripLeds[k] |= c;
}

//The room's own brightness, as a share of whatever the strip is set to. The reading comes from
//auto-brightness, which blanks the panels to take it - so this follows rather than measures, and
//does nothing at all when that is switched off. Log scale, for the same reason the panels use one:
//a room at 50 and one at 500 feel far further apart than 500 and 950 do.
static float stripAmbientScale() {
  if(!cfg.stripAutoEna || !cfg.autoBriEna || ambient < 0) return 1.0f;
  float dark = max(cfg.autoBriDark, 0) + 1.0f, bright = max(cfg.autoBriBright, 0) + 1.0f;
  if(bright < dark * 1.5f) bright = dark * 1.5f;
  float t = (log((float)ambient + 1.0f) - log(dark)) / (log(bright) - log(dark));
  t = constrain(t, 0.0f, 1.0f);
  float lo = constrain(cfg.stripAutoMin, 1, 100) / 100.0f;
  return lo + t * (1.0f - lo);
}

//Is this LED part of the blush? The map is the answer once the diagram has been used. Before that,
//fall back to the outer few of each side - right only if the chain happened to be laid that way.
static bool stripIsBlush(int idx) {
  int mapLen = cfg.stripBlushMap.length();
  if(mapLen) return idx < mapLen && cfg.stripBlushMap[idx] == '1';
  //No map picked yet, so guess: the middle of each side's run. On this mask the ten LEDs sit under
  //the eye rather than along the whole cheek, and the blush is the middle six of them - centred is
  //a far better guess than either end, and the diagram overrides it the moment it is used.
  for(uint8_t s = 0; s < 2; s++) {
    int len = stripSideLen(s), b = min((int)cfg.stripBlushNum, len), from = (len - b) / 2;
    for(int i = from; i < from + b; i++) if(stripIdx(s, i) == idx) return true;
  }
  return false;
}

//A DJ board's meter: green most of the way, yellow near the top, red at the very end. The scale
//runs out from the nose, so the loudest moments reach the ear.
static CRGB stripMeterColour(int i, int len) {
  float f = len > 1 ? (float)i / (len - 1) : 0;
  if(f < 0.60f) return CRGB(0, 255, 50);
  if(f < 0.85f) return CRGB(255, 170, 0);
  return CRGB(255, 0, 0);
}

//Everything the strip shows, worked out into stripLeds. Nothing here talks to the wire.
static void stripRender() {
  for(int i = 0; i < STRIP_MAX; i++) stripLeds[i] = CRGB::Black;
  uint8_t n = stripFitted();
  if(!n) return;
  uint32_t t = millis();

  if(stripTest) {                    //bench patterns, straight down the chain, mapping ignored
    switch(stripTest) {
      case 1: {                      //a rainbow rolling along the whole chain
        uint8_t head = (uint8_t)(t / 12), step = (uint8_t)(255 / n);
        for(int i = 0; i < n; i++) stripLeds[i] = CHSV((uint8_t)(head + i * step), 255, 255);
        break;
      }
      case 2:                        //one white dot walking 0 -> n-1, a fifth of a second a step
        stripLeds[(t / 200) % n] = CRGB::White;
        break;
      case 3:                        //solid red; if it comes out green the chain is RGB, not GRB
        for(int i = 0; i < n; i++) stripLeds[i] = CRGB::Red;
        break;
      case 5:                        //ends: green at the nose, red at the ear, per the reverse switches
        for(uint8_t s = 0; s < 2; s++) {
          int len = stripSideLen(s);
          for(int i = 0; i < 3 && i < len; i++) {
            stripSet(s, i, CRGB(0, 255, 60));
            stripSet(s, len - 1 - i, CRGB(255, 0, 0));
          }
        }
        break;
      default: break;
    }
    return;
  }

  //The display switch and the sleeping face both take the strip with them: with its own supply it
  //would otherwise sit glowing on your cheek with the mask off.
  if(!cfg.stripEna || !displayOn || sleeping) return;

  if(deathActive) {                  //the dying pulse outranks everything else the strip does
    float r = deathRed();
    if(r <= 0.002f) return;
    //Gentle pulses stay in the blush; a hard one spills along the run, so the panic reads as
    //bigger than the resting state rather than just brighter.
    float spill = max(0.0f, (r - 0.55f) * 1.8f);
    for(int i = 0; i < n; i++) {
      float k = stripIsBlush(i) ? r : r * spill;
      if(k <= 0.004f) continue;
      CRGB c = CRGB(255, 18, 10);
      c.nscale8_video((uint8_t)constrain((int)(k * 255.0f), 1, 255));
      stripLeds[i] = c;
    }
    return;
  }

  if(raveActive && cfg.stripRaveEna) {
    float lvl = raveLevel;
    if(raveMode != 0) {
      //Leaning on the loudest band rather than the average of all sixteen. Music puts its energy
      //in a handful of bands, so an average across the lot sits near the bottom and the meter
      //never fills - which is exactly what it was doing. The average still gets a say, so a single
      //spike does not slam it to the top on its own.
      float sum = 0, top = 0;
      for(int b = 0; b < RAVE_BANDS; b++) { sum += raveBand[b]; top = max(top, raveBand[b]); }
      lvl = 0.65f * top + 0.35f * (sum / RAVE_BANDS);
    }
    lvl = constrain(lvl * (constrain(cfg.stripRaveGain, 25, 400) / 100.0f), 0.0f, 1.0f);
    stripPeak = max(lvl, stripPeak - 0.012f);          //the mark falls back the way a real one does
    for(uint8_t s = 0; s < 2; s++) {
      int len = stripSideLen(s);
      int lit = (int)lroundf(lvl * len);
      for(int i = 0; i < lit && i < len; i++) stripSet(s, i, stripMeterColour(i, len));
      int pk = (int)lroundf(stripPeak * len) - 1;      //and sits just above the lit bar
      if(pk >= lit && pk < len) stripSet(s, pk, stripMeterColour(pk, len));
    }
    return;
  }

  CRGB col = CRGB((cfg.stripBlushCol >> 16) & 0xFF, (cfg.stripBlushCol >> 8) & 0xFF, cfg.stripBlushCol & 0xFF);
  float k = cfg.stripIdleEna ? 0.30f + 0.08f * sinf(t / 900.0f) : 0.0f;   //a slow breath when idle

  //A boop brings the blush up. Held mode keeps it up for as long as the paw is there and then
  //fades over stripBlushMs; otherwise the whole thing runs to that length and fades at the end.
  uint32_t hold = (uint32_t)max(cfg.stripBlushMs, 200);
  bool blushing = false;
  uint32_t since = t - stripBoopAt;
  if(cfg.stripBlushEna && stripBoopAt) {
    if(stripBoopHeld && cfg.stripBlushHold) {          //the paw is still on the snout
      blushing = true;
      k = since < 220 ? since / 220.0f : 1.0f;         //up fast, then simply stay
    } else if(since < hold) {
      blushing = true;
      uint32_t left = hold - since;
      k = 1.0f;
      if(since < 220 && !cfg.stripBlushHold) k = since / 220.0f;
      uint32_t fade = min(hold, 700UL);
      if(left < fade) k = (float)left / fade;          //and back down at the end
    }
  }
  if(blushing && cfg.stripFlareEna) {                  //the pale sweep, only if it is asked for
    for(uint8_t s = 0; s < 2; s++) {
      int len = stripSideLen(s);
      float head = since / 11.0f;                      //about 90 LEDs a second
      for(int i = 0; i < len; i++) {
        float d = head - i;
        if(d >= 0 && d < 5) {
          CRGB f = CRGB(255, 215, 240);
          f.nscale8_video((uint8_t)(255.0f * (1.0f - d / 5.0f)));
          stripAdd(s, i, f);
        }
      }
    }
  }

  //A paw on the way in, before it lands. boopSignal() is how far over the resting level the sensor
  //reads, so this is a real distance rather than a guess, and it tops out at the full blush which
  //the boop itself then holds. A boop already showing outranks it.
  //It rides Boop distance and nothing else: nothing at the resting level, full blush by the time
  //the paw is close enough to count as a boop. The only number that is not Boop distance is the
  //noise floor, and that is the sensor's own wobble rather than a setting - behind a visor the
  //reading wanders a few counts on its own, and without this the cheeks twitched at nothing.
  float proxTarget = 0;
  if(cfg.stripBlushEna && cfg.stripProxEna && !blushing && boopFloor >= 0 && cfg.boopThresh > 0) {
    if(stripProxBase < 0) stripProxBase = apdsprox;
    else stripProxBase += (apdsprox - stripProxBase) * STRIP_PROX_EASE;
    float sig = (float)apdsprox - stripProxBase;
    if(sig > STRIP_PROX_FLOOR)
      proxTarget = constrain((sig - STRIP_PROX_FLOOR) /
                             max(1.0f, (float)cfg.boopThresh - STRIP_PROX_FLOOR), 0.0f, 1.0f);
  } else {
    stripProxBase = -1;                            //switched off: start the baseline again next time
  }
  //Ease towards it rather than following it frame by frame. The reading is already a median of
  //five, and still wobbles; without this any single crossing shows as a flash. Up in about a fifth
  //of a second, down in about half, so it still feels like it is tracking the paw.
  stripProxLvl += (proxTarget - stripProxLvl) * (proxTarget > stripProxLvl ? 0.18f : 0.07f);
  if(stripProxLvl < 0.004f) stripProxLvl = 0.0f;
  if(stripProxLvl > k) k = stripProxLvl;

  if(k > 0.003f) {
    uint8_t scale = (uint8_t)constrain((int)(k * 255.0f), 1, 255);
    for(int i = 0; i < n; i++) {
      if(!stripIsBlush(i)) continue;
      CRGB c = col;
      c.nscale8_video(scale);
      stripLeds[i] |= c;
    }
  }
}

static void stripStep() {
  if(!stripReady) return;
  if(millis() - stripLastFrame < 33) return;        //thirty a second is plenty and leaves the panels alone
  stripLastFrame = millis();
  if(stripTest == 4) { GPIO.out_w1ts = stripMask; return; }   //pin held high for a multimeter
  stripRender();
  uint8_t n = stripFitted();
  if(stripIdAt >= 0) {                              //tapping the diagram: that one LED, white
    if(millis() < stripIdUntil) {
      for(int i = 0; i < STRIP_MAX; i++) stripLeds[i] = CRGB::Black;
      if(stripIdAt < n) stripLeds[stripIdAt] = CRGB::White;
    } else stripIdAt = -1;
  }
  //Only push a frame that has actually changed, and only count a change worth seeing. Exact
  //comparison meant a glow drifting by one level repainted thirty times a second, and every push is
  //time the MAX7219 chain is not being written to - which is what the face lagging was.
  uint8_t bri = (uint8_t)constrain((int)lroundf(cfg.bStrip * stripAmbientScale()), 0, 255);
  bool changed = !stripSentOnce || bri != stripSentBri;
  if(!changed) {
    const uint8_t *a = (const uint8_t *)stripSent, *b = (const uint8_t *)stripLeds;
    for(int i = 0; i < n * 3 && !changed; i++) changed = abs((int)a[i] - (int)b[i]) > 2;
  }
  if(!changed) return;
  memcpy(stripSent, stripLeds, sizeof(CRGB) * STRIP_MAX);
  stripSentBri = bri;
  stripSentOnce = true;
  stripShow(n, bri);
}

static void raveTables() {
  for(int i = 0; i < RAVE_FFT; i++) raveHann[i] = 0.5f - 0.5f * cosf(2.0f * PI * i / (RAVE_FFT - 1));
  //Music carries far more energy low than high. Lifting each band by the square root of its
  //frequency is the usual correction, so hats can reach the ear end instead of the kick owning it.
  for(int b = 0; b < RAVE_BANDS; b++) raveTilt[b] = sqrtf((RAVE_EDGES[b] + RAVE_EDGES[b + 1] - 1) / 2.0f);
  raveTablesReady = true;
}

//Radix 2, in place. Checked against numpy in simulation, to 1e-13.
static void raveFft(float *re, float *im) {
  const int n = RAVE_FFT;
  for(int i = 1, j = 0; i < n; i++) {
    int bit = n >> 1;
    for(; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if(i < j) { float a = re[i]; re[i] = re[j]; re[j] = a; a = im[i]; im[i] = im[j]; im[j] = a; }
  }
  for(int len = 2; len <= n; len <<= 1) {
    float ang = -2.0f * PI / len, wr = cosf(ang), wi = sinf(ang);
    for(int i = 0; i < n; i += len) {
      float cr = 1.0f, ci = 0.0f;
      for(int k = 0; k < len / 2; k++) {
        int a = i + k, b = i + k + len / 2;
        float xr = re[b] * cr - im[b] * ci, xi = re[b] * ci + im[b] * cr;
        re[b] = re[a] - xr; im[b] = im[a] - xi;
        re[a] += xr; im[a] += xi;
        float nt = cr * wr - ci * wi;
        ci = cr * wi + ci * wr;
        cr = nt;
      }
    }
  }
}

static void raveComputeVu() {
  float s = (float)raveSwingIn;
  if(raveVuFloor < 0 || s < raveVuFloor) raveVuFloor = s;       //down at once
  else raveVuFloor += (s - raveVuFloor) * 0.002f;               //up slowly: the room, not the music
  float above = s - raveVuFloor - RAVE_GATE;
  if(above < 0) above = 0;
  raveVuPeak = max(above, max(raveVuPeak * RAVE_FALL, RAVE_VU_MIN_PEAK));
  raveLevel = powf(min(1.0f, above / raveVuPeak), RAVE_CURVE);
  raveHold = max(raveLevel * 32.0f, raveHold - 0.6f);           //the peak tick falls back slowly
}

static void raveComputeSpectrum() {
  if(!raveTablesReady) raveTables();
  static float re[RAVE_FFT], im[RAVE_FFT];                      //static: 4 KB off the loop's stack
  for(int i = 0; i < RAVE_FFT; i++) {
    re[i] = raveRing[(raveRingAt + RAVE_RING - RAVE_FFT + i) % RAVE_RING] * raveHann[i];
    im[i] = 0.0f;
  }
  raveFft(re, im);
  float raw[RAVE_BANDS], top = 0;
  for(int b = 0; b < RAVE_BANDS; b++) {
    float v = 0;
    for(int k = RAVE_BIN(RAVE_EDGES[b]); k < RAVE_BIN(RAVE_EDGES[b + 1]); k++) v = max(v, sqrtf(re[k] * re[k] + im[k] * im[k]));
    v *= raveTilt[b] * RAVE_FFT_NORM;
    if(raveBandFloor[b] < 0 || v < raveBandFloor[b]) raveBandFloor[b] = v;
    else raveBandFloor[b] += (v - raveBandFloor[b]) * 0.002f;
    raw[b] = max(0.0f, v - raveBandFloor[b] - RAVE_GATE * 64.0f);
    top = max(top, raw[b]);
  }
  raveSpecPeak = max(top, max(raveSpecPeak * RAVE_FALL, RAVE_SPEC_MIN_PEAK));
  //Each band against its own loudest, not the kick's. Music is all bass by energy, so one scale for
  //the whole maw had the bass using it up and everything else a dot. The share of the overall peak
  //keeps a band with nearly nothing in it from being blown up to full height, and the minimum
  //keeps a quiet room dark (checked in simulation against the mic's hiss).
  float t[RAVE_BANDS], shared = 0;
  for(int b = 0; b < RAVE_BANDS; b++) {
    raveBandPeak[b] = max(raw[b], raveBandPeak[b] * RAVE_FALL);
    float scale = max(max(raveBandPeak[b], raveSpecPeak * RAVE_SPEC_SHARE), RAVE_SPEC_BAND_MIN);
    t[b] = min(1.0f, raw[b] / scale);
    shared += t[b];
  }
  //The shared part comes off after each band is on its own scale. Taken off the raw levels it was
  //the bass's size, and wiped out the quieter top bands completely.
  shared = shared / RAVE_BANDS * RAVE_SPEC_SHARED;
  for(int b = 0; b < RAVE_BANDS; b++) t[b] = min(1.0f, max(0.0f, t[b] - shared) * RAVE_SPEC_LIFT);
  //Blend each column a little with its neighbours, so one can't spike alone beside flat ones: that
  //was most of what read as random jumping.
  float blended[RAVE_BANDS];
  for(int b = 0; b < RAVE_BANDS; b++) {
    float l = t[b > 0 ? b - 1 : b], r = t[b < RAVE_BANDS - 1 ? b + 1 : b];
    blended[b] = min(1.0f, (1.0f - RAVE_SPEC_BLEND) * t[b] + RAVE_SPEC_BLEND * 0.5f * (l + r));
  }
  //The kick, from the raw bass rather than the scaled bands, so it is a real jump in the low end
  float bass = raw[0] + raw[1] + raw[2];
  if(raveKickGap < 255) raveKickGap++;
  if(raveBassAvg > 0 && bass > raveBassAvg * RAVE_KICK_RATIO && bass > raveBassPrev * 1.15f &&
     raveKickGap >= RAVE_KICK_GAP && bass > RAVE_SPEC_MIN_PEAK) {
    raveThump = max(raveThump, min(1.0f, (bass / raveBassAvg - 1.0f) / 1.5f));
    raveKickGap = 0;
  }
  raveBassAvg += (bass - raveBassAvg) * 0.05f;
  raveBassPrev = bass;
  bool full = false;
  for(int b = 0; b < RAVE_BANDS; b++) {
    float v = blended[b];
    bool loud = v >= RAVE_TOP_CAP;
    if(raveTired[b]) v = min(v, RAVE_TOP_CAP);   //held below the top after a stretch on it
    //Rises land over two or three frames; falls slide down at a steady speed rather than vanishing
    if(v > raveSmooth[b]) raveSmooth[b] += (v - raveSmooth[b]) * RAVE_SPEC_ATTACK;
    else raveSmooth[b] = max(v, raveSmooth[b] - RAVE_SPEC_DROP);
    float shape = max(0.0f, 1.0f - b / RAVE_THUMP_REACH);
    raveBand[b] = min(1.0f, raveSmooth[b] + raveThump * RAVE_THUMP_ROWS / 8.0f * shape);
    if(raveBand[b] >= 7.5f / 8.0f) raveHigh[b]++; else raveHigh[b] = 0;
    if(raveHigh[b] > RAVE_TOP_HOLD) { raveTired[b] = RAVE_TOP_REST; raveHigh[b] = 0; }
    else if(raveTired[b] && !loud) raveTired[b]--;   //the rest only counts once the sound lets go
    int h = (int)(raveBand[b] * 8.0f + 0.5f);
    raveStatSum[b] += h;
    if(h >= 8) full = true;
  }
  raveThump *= RAVE_THUMP_FALL;
  raveStatFrames++;
  if(full) raveStatFull++;
}

//One lit pixel at distance d from the nose on both maws, so the picture radiates from the middle
//of the face. The panel and column arithmetic is the slot machine's, which was checked on the real
//panels: on the left maw the nose is at the right-hand end, on the right maw at the left-hand end.
static void raveSet(uint64_t *w, int d, int r) {
  if(d < 0 || d > 31 || r < 0 || r > 7) return;
  for(int t = 0; t < 2; t++) {
    int pos = (t == 0) ? 31 - d : d;
    int p = mawStrips[t].mirrored ? (31 - pos) : pos;
    uint8_t panel = mawStrips[t].panel[p / 8];
    uint8_t col = mawStrips[t].mirrored ? (uint8_t)(7 - (p % 8)) : (uint8_t)(p % 8);
    if(panel < numOfSegm) w[panel] |= 1ULL << (r * 8 + col);
  }
}

static void raveDrawMaw(uint64_t *w) {
  for(int t = 0; t < 2; t++)
    for(int k = 0; k < 4; k++)
      if(mawStrips[t].panel[k] < numOfSegm) w[mawStrips[t].panel[k]] = 0;
  if(raveMode == 0) {                       //VU: a level out of the nose, with a peak tick
    int lit = (int)(raveLevel * 32.0f + 0.5f);
    for(int d = 0; d < lit; d++)
      for(int r = 1; r <= 6; r++) raveSet(w, d, r);
    int tick = min(31, (int)raveHold);
    if(raveHold >= 0.5f) { raveSet(w, tick, 0); raveSet(w, tick, 7); }
  } else {                                  //spectrum: bass at the nose, treble out at the ear
    for(int b = 0; b < RAVE_BANDS; b++) {
      int h = (int)(raveBand[b] * 8.0f + 0.5f);
      for(int r = 0; r < h; r++) raveSet(w, b * 2, 7 - r);
    }
  }
}

//--------------------------------//Fake low-battery shutdown
//A bit, not a measurement: nothing here reads a battery. Six and a half seconds of staged failure
//ending in an apparently dead mask, then it comes back by itself. Timings are from the top.
#define DEATH_TWITCH  1000        //one hard twitch, and the cheeks pulse once
#define DEATH_DROPOUT 2400        //panels start cutting out
#define DEATH_BATTERY 3600        //a battery on each maw, draining
#define DEATH_CORRUPT 5000        //tearing, inverted blocks, the brightness sagging
#define DEATH_STUTTER 6000        //the face cuts in and out, dimmer each time
#define DEATH_COLLAPSE 6600       //the picture squeezes to a line, like a tube losing its power
#define DEATH_DARK    8500        //dark, with a couple of dying blips
//Past DEATH_DARK it holds there, playing dead, until Wake it up on the page or any button or
//remote press - unless Stay off is switched off, in which case it comes back by itself.

static uint32_t deathSeed = 1;
static inline uint32_t deathRand() {          //a cheap generator, so the glitch is not random() spam
  deathSeed = deathSeed * 1664525UL + 1013904223UL;
  return deathSeed >> 8;
}

//How hot the cheeks are at this moment, 0 to 1. Shared with stripRender().
float deathRed() {
  if(!deathActive) return 0.0f;
  unsigned long t = millis() - deathAt;
  if(t < DEATH_TWITCH)   return max(0.0f, 1.0f - fabsf((float)t - 500.0f) / 420.0f);
  if(t < DEATH_DROPOUT)  return max(0.0f, 0.55f + 0.45f * sinf((t - DEATH_TWITCH) / 1100.0f * TWO_PI));
  if(t < DEATH_BATTERY)  return max(0.0f, 0.5f + 0.5f * sinf((t - DEATH_DROPOUT) / 1000.0f * TWO_PI * 2.0f));
  if(t < DEATH_CORRUPT)  return max(0.0f, 0.5f + 0.5f * sinf((t - DEATH_BATTERY) / 1100.0f * TWO_PI * 3.5f));
  if(t < DEATH_STUTTER)  return (((t - DEATH_CORRUPT) / 225) % 2 == 0) ? 1.0f : 0.08f;
  if(t < DEATH_COLLAPSE) return 1.0f;                       //one last flash as the picture goes
  if(t < DEATH_DARK) {                                      //dying blips in the dark
    unsigned long u = t - DEATH_COLLAPSE;
    if(u > 440 && u < 620) return 0.45f;
    if(u > 1000 && u < 1090) return 0.18f;
    return 0.0f;
  }
  return 0.0f;
}

//A battery outline on each maw, draining. One per side rather than one across the middle: the
//bottom panel row has a gap where the two maws meet, and anything centred falls down it.
static void deathBattery(uint64_t *w, float fill) {
  for(int d = 3; d <= 24; d++) { raveSet(w, d, 1); raveSet(w, d, 6); }     //top and bottom
  for(int r = 1; r <= 6; r++)  { raveSet(w, 3, r); raveSet(w, 24, r); }    //the two ends
  for(int r = 2; r <= 5; r++)  raveSet(w, 26, r);                          //the nub
  int bars = (int)(18.0f * constrain(fill, 0.0f, 1.0f) + 0.5f);
  for(int i = 0; i < bars; i++)
    for(int r = 2; r <= 5; r++) raveSet(w, 5 + i, r);
}

static void deathRender() {
  unsigned long t = millis() - deathAt;
  uint64_t w[MATRIXESNUM];
  for(int i = 0; i < MATRIXESNUM; i++) w[i] = 0;
  bool haveFace = visorNow && visorNow->frames && numOfSegm &&
                  currentVisorFrame < visorNow->numOfFrames;
  if(haveFace)
    for(int i = 0; i < numOfSegm && i < MATRIXESNUM; i++)
      w[i] = visorNow->frames[currentVisorFrame].leds[i];

  auto dropPanel = [&]() { w[deathRand() % max(1, (int)numOfSegm)] = 0; };
  auto tearRow = [&]() {                      //one byte row of one panel, rolled sideways
    int p = deathRand() % max(1, (int)numOfSegm), r = deathRand() % 8;
    int s = (int)(deathRand() % 7) - 3;
    uint8_t row = (w[p] >> (r * 8)) & 0xFF;
    row = (s >= 0) ? (uint8_t)(row << s | row >> (8 - s)) : (uint8_t)(row >> -s | row << (8 + s));
    w[p] = (w[p] & ~((uint64_t)0xFF << (r * 8))) | ((uint64_t)row << (r * 8));
  };
  auto invert = [&]() {
    int p = deathRand() % max(1, (int)numOfSegm), r = deathRand() % 8;
    w[p] ^= (uint64_t)(deathRand() & 0xFF) << (r * 8);
  };
  auto squeeze = [&](float u) {               //keep only the middle rows, closing in
    int keep = max(1, (int)(8.0f * (1.0f - u) + 0.5f));
    int lo = (8 - keep) / 2, hi = lo + keep - 1;
    for(int p = 0; p < MATRIXESNUM; p++)
      for(int r = 0; r < 8; r++)
        if(r < lo || r > hi) w[p] &= ~((uint64_t)0xFF << (r * 8));
  };

  if(t < DEATH_TWITCH) {
    if(t > 420 && t < 520) { tearRow(); tearRow(); tearRow(); }
  } else if(t < DEATH_DROPOUT) {
    if(deathRand() % 100 < 35) dropPanel();
    if(deathRand() % 100 < 15) tearRow();
  } else if(t < DEATH_BATTERY) {
    for(int p = 0; p < MATRIXESNUM; p++)      //clear the maws, the battery goes there
      for(int k = 0; k < 2; k++)
        for(int j = 0; j < 4; j++)
          if(mawStrips[k].panel[j] < numOfSegm) w[mawStrips[k].panel[j]] = 0;
    deathBattery(w, 0.34f - (t - DEATH_DROPOUT) / 1000.0f * 0.22f);
    if(deathRand() % 100 < 22) tearRow();
  } else if(t < DEATH_CORRUPT) {
    dropPanel();
    for(int i = 0; i < 3; i++) tearRow();
    if(deathRand() % 100 < 60) invert();
  } else if(t < DEATH_STUTTER) {
    if(((t - DEATH_CORRUPT) / 225) % 2) {
      for(int i = 0; i < MATRIXESNUM; i++) w[i] = 0;        //off beat: gone
    } else {
      for(int i = 0; i < 4; i++) tearRow();
      dropPanel(); dropPanel();
    }
  } else if(t < DEATH_COLLAPSE) {
    squeeze((float)(t - DEATH_STUTTER) / (DEATH_COLLAPSE - DEATH_STUTTER));
  } else {
    for(int i = 0; i < MATRIXESNUM; i++) w[i] = 0;          //dark
  }
  mawPush(w);
}

void deathStart(const String &backTo) {
  if(visorType != "MAX72XX" || deathActive) return;
  deathBackTo = (backTo != "") ? backTo : baseFace();
  deathActive = true;
  deathHeldDrawn = false;
  deathAt = millis();
  deathSeed = millis() | 1;
  logPrint(F("[I] Low battery (not really)"));
}

void deathEnd() {
  if(!deathActive) return;
  deathActive = false;
  if(deathBackTo != "" && deathBackTo != "POSTAnimLoad") loadAnim(deathBackTo, "");
  deathBackTo = "";
  instantReload = true;
  screenPrevValid = false;
  logPrint(F("[I] Low battery: back"));
}

void deathStep() {
  if(deathStartReq) { deathStartReq = false; if(!deathActive && !dinoActive && !slotActive) deathStart(""); }
  if(deathStopReq)  { deathStopReq = false; deathEnd(); }
  if(!deathActive) return;
  if(millis() - deathAt >= DEATH_DARK) {
    if(!cfg.deathHoldEna) { deathEnd(); return; }
    //Playing dead. One dark frame and then the panels are left alone, rather than pushing black
    //at them thirty times a second for as long as nobody notices.
    if(!deathHeldDrawn) { deathRender(); deathHeldDrawn = true; }
    return;
  }
  deathRender();
}

//The inside screen in rave mode: RAVE and the time on the yellow part, and under it a little copy
//of the face read back from the panels, so the maw's meter shows, beside what it is listening to
//and how loud the last second got. Once a second: it is there to glance at, not to watch. It used
//to be a still RAVE MODE, because sending the screen held the maw up; the sending now happens on
//the other core (screenSend), and only the rows that changed go at all.
#define RAVE_SCREEN_MS 1000
static float raveLoudPeak = 0;            //loudest frame since the screen was last drawn, 0-1
static unsigned long raveScreenAt = 0, raveGapMax = 0;

static void raveScreenNote() {            //each maw frame: how loud is it, against the peak so far
  float v = raveLevel;
  if(raveMode != 0) {                     //the spectrum has no level of its own: the bands' average
    v = 0;
    for(int b = 0; b < RAVE_BANDS; b++) v += raveBand[b];
    v /= RAVE_BANDS;
  }
  raveLoudPeak = max(raveLoudPeak, v);
}

static void raveScreen() {
  if(raveScreenDrawn && millis() - raveScreenAt < RAVE_SCREEN_MS) return;
  raveScreenAt = millis();
  memset(screenBuf, 0, 128 * 8);
  screenDrawText(screenBuf, F("RAVE"), 1, 0, 2);
  int mins = clockMinutesNow();
  if(mins >= 0) {                          //no phone has said the time yet: leave it off
    int h = mins / 60, m = mins % 60;
    String t;
    if(clockIs24) t = (h < 10 ? "0" : "") + String(h);
    else t = String(h % 12 == 0 ? 12 : h % 12);
    t += (m < 10 ? ":0" : ":") + String(m);
    if(!clockIs24) t += mins < 720 ? "am" : "pm";
    screenDrawText(screenBuf, t, 127 - screenTextWidth(t, 1), 4, 1);
  }
  uint64_t panels[14] = {};
  for(int p = 0; p < MATRIXESNUM && p < 14; p++) {
    uint64_t w = 0;
    for(int r = 0; r < 8; r++) for(int c = 0; c < 8; c++)
      if(mx.getPoint(r, c + p * 8)) w |= 1ULL << (r * 8 + c);
    panels[p] = w;
  }
  screenDrawHalfFace(screenBuf, panels, 2, 23, 1);
  screenDrawText(screenBuf, raveMode ? F("SPECTRUM") : F("VU BAR"), 42, 24, 1);
  bool hearing = raveUseMic && (!micIs("I2S") || micI2SReady);
  screenDrawIcon(screenBuf, hearing ? "mic" : "micOff", 42, 36, 1);
  screenDrawText(screenBuf, hearing ? F("mic") : F("no mic"), 52, 36, 1);
  //How loud the last second got: an outline, filled to the peak
  for(int x = 42; x <= 125; x++) { screenBuf[(49 >> 3) * 128 + x] |= 1 << (49 & 7); screenBuf[(58 >> 3) * 128 + x] |= 1 << (58 & 7); }
  for(int y = 49; y <= 58; y++) { screenBuf[(y >> 3) * 128 + 42] |= 1 << (y & 7); screenBuf[(y >> 3) * 128 + 125] |= 1 << (y & 7); }
  int fill = (int)(constrain(raveLoudPeak, 0.0f, 1.0f) * 80 + 0.5f);
  for(int x = 44; x < 44 + fill; x++)
    for(int y = 51; y <= 56; y++) screenBuf[(y >> 3) * 128 + x] |= 1 << (y & 7);
  raveLoudPeak = 0;
  if(!raveScreenDrawn) screenPrevValid = false;   //coming from the layout: send all of it
  screenPush();
  raveScreenDrawn = true;
}

//Without the mic, a made-up groove instead, so rave mode still looks alive with the mic left alone:
//120 beats a minute, the bass end thumping on each beat and a wave rolling out along the rest. It
//writes the same raveLevel and raveBand the mic path does, so the drawing never knows the difference.
static void raveComputeSynth() {
  float t = millis() / 1000.0f;
  float beat = expf(-fmodf(t, 0.5f) * 7.0f);         //a thump that dies away before the next
  if(raveMode == 0) {
    raveLevel = 0.30f + 0.62f * beat;
    raveHold = max(raveLevel * 32.0f, raveHold - 0.6f);
  } else {
    for(int b = 0; b < RAVE_BANDS; b++) {
      float x = (float)b / RAVE_BANDS;                  //0 at the nose, nearly 1 at the ear
      float wave = 0.5f + 0.5f * sinf(2.0f * PI * (1.3f * x - 0.7f * t));
      raveBand[b] = constrain(0.18f + 0.42f * wave + 0.45f * beat * (1.0f - x), 0.0f, 1.0f);
    }
  }
}

//Forget what the room sounded like. On a start, and whenever the mic is switched back on: a floor
//and a peak left over from before, or from the made-up groove, would be wrong for a while.
static void raveReset() {
  raveVuFloor = -1; raveVuPeak = 0; raveLevel = 0; raveHold = 0; raveSpecPeak = 0;
  for(int b = 0; b < RAVE_BANDS; b++) {
    raveBandFloor[b] = -1; raveBand[b] = 0; raveBandPeak[b] = 0; raveSmooth[b] = 0; raveHigh[b] = 0; raveTired[b] = 0;
  }
  raveBassAvg = 0; raveBassPrev = 0; raveThump = 0; raveKickGap = 99;
}

static bool raveFaceDrawable() {
  return visorNow && visorNow->frames && !dinoActive && !slotActive &&
         (visorNow->type == 0 || (visorNow->type == 1 && visorType == "MAX72XX"));
}

static void raveStart() {
  if(visorType != "MAX72XX" || !visorNow || numOfSegm == 0) return;
  for(int t = 0; t < 2; t++)
    for(int k = 0; k < 4; k++)
      if(mawStrips[t].panel[k] >= numOfSegm) return;            //not this mask's layout
  if(raveUseMic && micIs("I2S") && !micI2SReady) micI2SReady = micI2SBegin();
  if(raveUseMic && micIs("I2S") && !micI2SReady) logPrint(F("[E] Rave mode: the mic did not start, so the maw will stay still"));
  raveReset();
  raveActive = true;
  raveScreenDrawn = false;
  raveLastFrame = 0;
  raveGapMax = 0;
  raveLoudPeak = 0;
  raveStatFrames = raveStatFull = 0;
  raveClipped = 0;
  for(int b = 0; b < RAVE_BANDS; b++) raveStatSum[b] = 0;
  screenSendMaxUs = 0;
  logPrint(String(F("[I] Rave mode: ")) + (raveMode ? "spectrum" : "VU bar") +
           (raveUseMic ? ", from the mic" : ", mic off"));
}

static void raveStop() {
  raveActive = false;
  raveScreenDrawn = false;
  screenPrevValid = false;
  if(raveFaceDrawable()) setAllVisor(visorLedsNEW, 0, currentVisorFrame);   //the face's own maw back
  //The maw asks for a frame every 33 ms, so a longest wait near that means nothing held it up
  logPrint(String(F("[I] Rave mode: off. Longest wait between maw frames ")) + String(raveGapMax) +
           F(" ms; longest screen send ") + String(screenSendMaxUs / 1000.0f, 1) +
           (screenTaskH ? F(" ms, on the other core") : F(" ms, in the loop")));
  if(raveStatFrames) {                     //spectrum only: how the maw actually sat, nose to ear
    String avg;
    for(int b = 0; b < RAVE_BANDS; b++) avg += String(raveStatSum[b] / (float)raveStatFrames, 1) + (b < RAVE_BANDS - 1 ? " " : "");
    logPrint(String(F("[I] Rave spectrum: ")) + String(raveStatFrames / 30) + F(" s, full height on ") +
             String(100.0f * raveStatFull / raveStatFrames, 1) + F("% of frames, average rows nose to ear: ") + avg);
  }
  if(raveUseMic) logPrint(String(F("[I] Rave mic: ")) + String(raveClipped) +
                          (raveClipped ? F(" samples at the top of its range (it was distorting)") : F(" samples clipped")));
}

void setAllVisor(struct CRGB *ledArray, long ledColor, int visorFrame) {
  //The games draw the panels themselves. Speech, mouth bob, blinks and the warm-up all repaint
  //the face on their own timers, and without this they flashed it over the game between ticks.
  if(dinoActive || slotActive || deathActive) return;
  if(!visorNow || !visorNow->frames || visorFrame < 0 || visorFrame >= visorNow->numOfFrames) return;
  uint64_t tempLeds[MATRIXESNUM];
  memcpy(tempLeds, visorNow->frames[visorFrame].leds, sizeof(tempLeds));
  if(raveActive) {
    raveDrawMaw(tempLeds);                  //the maw is the visualiser's; speech and bob stand aside
  } else {
    if(speaking) {
      dynamicSpeak(tempLeds, visorNow->isMouth, micVolume);
    }
    if(bobUp) { //mouth bob: shift the mouth panels up a row. Row i sits in byte i, so >>8 is up.
      for(int y = 0; y < numOfSegm; y++) {
        if(visorNow->isMouth[y]) tempLeds[y] >>= 8;
      }
    }
  }
  if(blinkStep > 0) {
    //Close the eyes by squeezing their artwork toward the middle: keep the rows in a band that
    //shrinks as the blink deepens. Eye panels are the ones that are neither mouth nor nose, which
    //on this layout is the four at the ends. Row r sits in byte r of the panel's word.
    for(int y = 0; y < numOfSegm; y++) {
      if(visorNow->isMouth[y] || y == noseLeftPanel || y == noseRightPanel) continue;
      for(int r = 0; r < 8; r++) {
        if(r >= blinkStep && r <= 7 - blinkStep) continue;
        tempLeds[y] &= ~(0xFFULL << (r * 8));
      }
    }
  }
  int bphase = boopPhase();
  if(bphase >= 0) { //boop counter: the number takes over both nose panels while it pops
    const BoopStage &bst = boopStages[bphase];
    int shown = cfg.boopCount % 100000;         //five digits is all the strip holds
    uint64_t w = (bst.kind == 0) ? boopBarWord(bst.amount)
                                 : boopDigitsWord(shown, bst.amount,
                                     boopScrollOffset(millis() - boopShownAt, shown));
    if(noseLeftPanel  < numOfSegm) tempLeds[noseLeftPanel]  = w;
    if(noseRightPanel < numOfSegm) tempLeds[noseRightPanel] = w;
  }
  for(int y = 0; y < numOfSegm; y++) {
    for (int i = 0; i < 8; i++) {
      byte row = (tempLeds[y] >> i * 8) & 0xFF; //---------remove byte from upper global
      for (int j = 0; j < 8; j++) {
        if(visorType == "WS2812") {
          long tempColor = ledColor; //use given color
          if(ledColor == 0) { //if not given a color
            if(visorNow->frames[visorFrame].ppColor[y][(i*8)+j] != 0) { //use ppColor if available
              tempColor = visorNow->frames[visorFrame].ppColor[y][(i*8)+j];
            } else if(visorNow->frames[visorFrame].fColor[y] != 0) { //if not, use fColor if available
              tempColor = visorNow->frames[visorFrame].fColor[y];
            } else { // else config color
              tempColor = cfg.visColor;
            }
          }
          if(oldMatrixFix) {
            ledArray[(y*64)+(i*8)+((i%2!=0)?j:7-j)] = (bitRead(row,j))?tempColor:CRGB::Black; //includes fix for bad rgbmatrix
          } else {
            ledArray[(y*64)+(i*8)+j] = (bitRead(row,j))?tempColor:CRGB::Black;
          }
        } else if (visorType == "MAX72XX") {
          mx.setPoint(i, j+(y*8), bitRead(row, j)); //MAXstuff
        }
      }
    }
  }
  FdisplayVisor = true;
}

//--------------------------------//Auto-brightness
//A light reading -> the brightness it should give. Log scale between the dark and bright calibration
//points, because eyes see light that way: a room at 50 and one at 500 feel far more different than
//500 and 950. A change has to be worth over half a step, so it can't hover between two levels.
bool liveRebase = false; //hybrid: re-take the live reference once the panels have settled after a blank

void setAmbient(float v) {
  ambient = (int)(v + 0.5f);
  lastMeasureAt = millis();
  float dark = max(cfg.autoBriDark, 0) + 1.0f;
  float bright = max(cfg.autoBriBright, 0) + 1.0f;
  if(bright < dark * 1.5f) bright = dark * 1.5f;
  float t = (log(v + 1.0f) - log(dark)) / (log(bright) - log(dark));
  t = constrain(t, 0.0f, 1.0f);
  int lo = min(cfg.autoBriMin, cfg.autoBriMax), hi = max(cfg.autoBriMin, cfg.autoBriMax);
  float want = lo + t * (hi - lo);
  int8_t before = autoLevel;
  if(autoLevel < 0 || fabsf(want - autoLevel) >= 0.6f) autoLevel = (int8_t)lround(want);
  autoLevel = constrain(autoLevel, lo, hi); //the clamps may have just changed
  if(autoLevel != before) logPrint("[I] Light " + String(ambient) + ": brightness " + String(autoLevel));
}

void autoBrightnessStep() {
  unsigned long now = millis();
  if(!cfg.autoBriEna || visorType != "MAX72XX" || !boopIs("APDS9930") || !ToFInitDone) {
    if(blanking) { blanking = false; displayDirty = true; } //sensor gone mid-blank: put the panels back
    if(autoShown >= 0) { autoLevel = autoShown = -1; brightnessDirty = true; } //back to the manual brightness
    return;
  }

  if(blanking) { //panels are off: once a whole light reading fits in the dark, take it and switch them back on
    if(now - blankStart >= BLANK_MS) {
      int v = apds9930Read16(0x14);
      blanking = false;
      mx.control(MD_MAX72XX::SHUTDOWN, displayOn ? MD_MAX72XX::OFF : MD_MAX72XX::ON);
      alsSkipUntil = now + 250;           //the next reading straddles the blank
      if(v >= 0) { setAmbient(v); liveRebase = true; }
    }
    return;
  }

  bool asked = autoBriMeasureReq;
  if((asked || autoLevel < 0 || now - autoLastCheck >= (unsigned long)cfg.autoBriSecs * 1000UL)
     && transPhase == 0 && wakeFlickPhase == 0 && !booping) { //never blink over a face change, a warm-up or a boop
    autoBriMeasureReq = false;
    autoLastCheck = now;
    bool blank = cfg.autoBriMode != "live";
    if(cfg.autoBriMode == "hybrid" && !asked && ambient >= 0) {
      if(liveRebase && autoShown == autoLevel) { //settled since the last blank: the live reading with the panels at this level is the new reference
        liveAtBlank = ambientLive;
        liveRebase = false;
        blank = false;
      } else if(!liveRebase) {
        float moved = liveAtBlank > 0 ? fabsf(ambientLive - liveAtBlank) / max(liveAtBlank, 5.0f) : 1.0f;
        blank = moved >= 0.25f || ++hybridSkips >= 10; //and every tenth check regardless, in case the reference drifted
      } else {
        blank = false;                    //still stepping to the last level: look again next time
      }
    }
    if(cfg.autoBriMode == "live") {
      if(ambientLive >= 0) setAmbient(ambientLive);
    } else if(blank) {
      hybridSkips = 0;
      if(!displayOn) {                    //already dark: nothing to blank
        int v = apds9930Read16(0x14);
        if(v >= 0) { setAmbient(v); liveRebase = true; }
      } else {
        blanking = true;
        blankStart = now;
        mx.control(MD_MAX72XX::SHUTDOWN, MD_MAX72XX::ON);
      }
    }
  }

  if(autoLevel >= 0 && autoShown != autoLevel && transPhase == 0 && now - autoLastStep >= 120) { //ease there a step at a time
    autoLastStep = now;
    autoShown = autoShown < 0 ? autoLevel : autoShown + (autoLevel > autoShown ? 1 : -1);
    brightnessDirty = true;
  }
}

//--------------------------------//Status screen from screen.json
inline bool oledLegacy() { return cfg.oledEna && oledInitDone && !screenHasLayout(); }

//The JSON the web task serves, for /health. Built here, on the loop task, only when something changed.
static void healthBuildJson() {
  JsonDocument d;
  d["seq"] = healthSeq;
  d["uptime"] = millis() / 1000;
  JsonArray parts = d["parts"].to<JsonArray>();
  for(int p = 0; p < HP_COUNT; p++) {
    JsonObject o = parts.add<JsonObject>();
    o["id"] = healthIds[p];
    o["name"] = healthNames[p];
    o["state"] = health[p].st == 0 ? "off" : health[p].st == 1 ? "ok" : health[p].warned ? "failed" : "retrying";
    o["why"] = health[p].why;
    o["for"] = health[p].st == 2 ? (millis() - health[p].badSince) / 1000 : 0;
    o["retries"] = health[p].retries;
  }
  JsonArray ev = d["events"].to<JsonArray>();
  for(int i = 0; i < healthEvCount; i++) {           //newest first
    HealthEvent &e = healthEv[(healthEvNext + HEALTH_EVENTS - 1 - i) % HEALTH_EVENTS];
    JsonObject o = ev.add<JsonObject>();
    o["ago"] = (millis() - e.at) / 1000;
    o["text"] = e.text;
    o["bad"] = e.bad;
  }
  String out;
  serializeJson(d, out);
  xSemaphoreTake(healthMutex, portMAX_DELAY);
  healthJson = out;
  xSemaphoreGive(healthMutex);
}

void healthStep() {
  if(millis() - lastHealthAt < 500) return;
  lastHealthAt = millis();
  uint32_t now = millis();

  //Mic: read for Speech, for rave with its mic on, or for a phone listening over WiFi
  bool micUsed = (raveActive ? raveUseMic : cfg.speechEna) || micStreamOn;
  if(!micUsed) micWantedSince = 0;
  else if(!micWantedSince) { micWantedSince = now; micGotAt = micVaryAt = now; }
  bool micSettled = micUsed && now - micWantedSince > 3000;
  const char *micWhy = nullptr;
  if(micIs("I2S") && !micI2SReady)   micWhy = "did not start - check its wires";
  else if(now - micGotAt > 2000)     micWhy = "is sending no sound at all";
  else if(now - micVaryAt > 3000)    micWhy = "hears dead silence - unplugged or broken";
  if(micSettled && micWhy && micIs("I2S") && now - lastMicRetry >= 5000) {
    lastMicRetry = now;
    health[HP_MIC].retries++;
    micI2SReady = micI2SBegin();
    micGotAt = micVaryAt = now;          //give the restarted mic a fair chance before judging again
  }
  if(micSettled) healthSet(HP_MIC, true, micWhy == nullptr, micWhy ? micWhy : "");
  else if(!micUsed) healthSet(HP_MIC, false, true, "");

  //Boop sensor
  bool boopUsed = cfg.boopEna && boopIsApds();
  if(boopUsed && boopIs("APDS9930") && ToFInitDone && !boopStuck && now - boopVaryAt > 60000) {
    boopStuck = true;                    //a minute without a flicker of change: restart it
    ToFInitDone = false;
    boopVaryAt = now;
    logPrint(F("[E] Boop sensor stuck on one reading: restarting it"));
  }
  healthSet(HP_BOOP, boopUsed, ToFInitDone && !boopStuck,
            !ToFInitDone && !boopStuck ? "is not answering - check its wires" : "is stuck on one reading");

  //Tilt sensor: tilt faces, and sleep when left alone
  bool tiltUsed = cfg.tiltEna || cfg.sleepEna;
  if(tiltUsed && tiltInitDone && !tiltStuck && now - tiltVaryAt > 10000) {
    tiltStuck = true;
    tiltInitDone = false;
    tiltVaryAt = now;
    logPrint(F("[E] Tilt sensor frozen on one reading: restarting it"));
  }
  healthSet(HP_TILT, tiltUsed, tiltInitDone && !tiltStuck,
            !tiltInitDone && !tiltStuck ? "is not answering - check its wires" : "is frozen on one reading");

  //Inside screen
  healthSet(HP_SCREEN, cfg.oledEna, oledInitDone, "is not answering - check its wires");

  //the age of each problem and event changes every second, so the JSON is rebuilt that often anyway
  static uint32_t builtAt = 0;
  if(healthDirty || now - builtAt >= 1000) {
    healthDirty = false;
    builtAt = now;
    healthBuildJson();
  }
}

//A solid square with a ! cut out of it: a triangle at 8 pixels reads as a bell. Top row first, bit 7 leftmost
static const uint8_t HEALTH_ICON[8] = {0xFF, 0xE7, 0xE7, 0xE7, 0xE7, 0xFF, 0xE7, 0xFF};

static void healthPx(uint8_t *buf, int x, int y, bool on) {
  if(x < 0 || x > 127 || y < 0 || y > 63) return;
  if(on) buf[(y >> 3) * 128 + x] |= 1 << (y & 7);
  else   buf[(y >> 3) * 128 + x] &= ~(1 << (y & 7));
}

static void healthIcon(uint8_t *buf, int x, int y) {
  for(int r = -1; r < 9; r++) for(int c = -1; c < 9; c++) healthPx(buf, x + c, y + r, false);   //a clear margin
  for(int r = 0; r < 8; r++) for(int c = 0; c < 8; c++)
    if(HEALTH_ICON[r] & (0x80 >> c)) healthPx(buf, x + c, y + r, true);
}

//Drawn over whatever page is up: the one-off message, or else the icon while something is broken
static void healthOverlay(uint8_t *buf) {
  if(healthMsgPending) { healthMsgPending = false; healthMsgUntil = millis() + 5000; }
  if(healthMsgUntil && millis() < healthMsgUntil) {
    memset(buf, 0, 1024);
    for(int l = 0; l < 3; l++) {
      if(healthMsg[l] == "") continue;
      //the first line big in the yellow band; the others big if they fit, small if not
      uint8_t size = (l == 0 || screenTextWidth(healthMsg[l], 2) <= 126) ? 2 : 1;
      int y = l == 0 ? 0 : (l == 1 ? 22 : 44);
      if(size == 1) y += 4;
      screenDrawText(buf, healthMsg[l], (128 - screenTextWidth(healthMsg[l], size)) / 2, y, size);
    }
    if(healthMsg[0] == "PROBLEM") { healthIcon(buf, 2, 4); healthIcon(buf, 118, 4); }
    return;
  }
  healthMsgUntil = 0;
  if(healthAnyWarned()) healthIcon(buf, 119, 4);
}

//--------------------------------//Phone alerts: what arrives, what the button does, what the screen shows
enum { PU_NONE, PU_PIN, PU_LINKED, PU_RING, PU_CALL, PU_DECLINED, PU_TEXT, PU_PICK, PU_LISTEN, PU_WAIT, PU_CONFIRM, PU_DONE };
uint8_t phoneUi = PU_NONE;
uint32_t phoneUiUntil = 0;                 //0 = stays until something moves it on
bool phoneUiWas = false;                   //to put the normal screen back properly afterwards
//An alert that just arrives only shows: the button stays the mask's, so a press meant for the next
//face never answers a call or opens a reply by accident. Tap-then-hold (the menu gesture) opens it,
//and from then on the button belongs to the call or the reply until it is done.
bool phoneOwned = false;
String phCallName;
bool phCallRinging = false, phCallActive = false;
uint32_t phCallStart = 0, phRingAt = 0;
struct PhText { String key, from, body; bool canReply; };
#define PH_TEXTS 6
PhText phTexts[PH_TEXTS];                  //newest first
int phTextCount = 0;
String phKey, phFrom;                      //the text the screen and the button are about
#define PH_REPLIES 8
String phReplies[PH_REPLIES];
int phReplyCount = 0, phPick = 0;
String phHeard, phWaitText;
String phDone[3];                          //title, big line, small line
const uint8_t *phDoneIcon = nullptr;
uint32_t phListenAt = 0, phAudRead = 0;
uint8_t phAudSeq = 0;
int32_t phAdPred = 0; int phAdIdx = 0;
uint8_t phLevels[13];                      //the bars on the dictation screen
uint32_t phHealthSent = 0;
//button state while the phone owns the button: a shorter hold than the face button's, so answering is quick
bool phBtnDown = false, phBtnHoldDone = false;
uint32_t phBtnAt = 0;
#define PH_HOLD_MS 700

static const uint8_t PH_ICON_PHONE[8] = {0x60,0xE0,0xC0,0xC0,0x60,0x33,0x1F,0x0E};
static const uint8_t PH_ICON_MAIL[8]  = {0xFF,0xC3,0xA5,0x99,0x81,0x81,0xFF,0x00};
static const uint8_t PH_ICON_MIC[8]   = {0x18,0x3C,0x3C,0x3C,0xBD,0x42,0x3C,0x18};
static const uint8_t PH_ICON_OK[8]    = {0x00,0x01,0x03,0x86,0xCC,0x78,0x30,0x00};
static const uint8_t PH_ICON_X[8]     = {0x00,0xC3,0x66,0x3C,0x18,0x3C,0x66,0xC3};

bool phoneLinked() { return phoneConn != BLE_HS_CONN_HANDLE_NONE && phoneTx; }

void phoneSend(const String &s) {
  if(!phoneLinked()) return;
  phoneTx->notify((const uint8_t *)s.c_str(), s.length(), phoneConn);
}

static void phoneShow(uint8_t ui, uint32_t forMs, bool owned = false) {
  phoneUi = ui;
  phoneOwned = owned && ui != PU_NONE;
  phoneUiUntil = forMs ? millis() + forMs : 0;
}

static void phoneDoneScreen(const uint8_t *icon, const String &title, const String &big, const String &small, uint32_t ms) {
  phDoneIcon = icon; phDone[0] = title; phDone[1] = big; phDone[2] = small;
  phoneShow(PU_DONE, ms);
}

static int phTextFind(const String &key) {
  for(int i = 0; i < phTextCount; i++) if(phTexts[i].key == key) return i;
  return -1;
}
static void phTextRemove(const String &key) {
  int i = phTextFind(key);
  if(i < 0) return;
  for(; i < phTextCount - 1; i++) phTexts[i] = phTexts[i + 1];
  phTextCount--;
}

//--- dictation: the mic, squeezed to IMA ADPCM (four bits a sample) so it fits down Bluetooth
static const int16_t adStep[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,
  107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,
  1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,
  12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
static const int8_t adIdx[16] = {-1,-1,-1,-1,2,4,6,8,-1,-1,-1,-1,2,4,6,8};
static uint8_t adEnc(int16_t s) {
  int step = adStep[phAdIdx], diff = s - phAdPred, delta = step >> 3;
  uint8_t code = 0;
  if(diff < 0) { code = 8; diff = -diff; }
  if(diff >= step) { code |= 4; diff -= step; delta += step; }
  step >>= 1; if(diff >= step) { code |= 2; diff -= step; delta += step; }
  step >>= 1; if(diff >= step) { code |= 1; delta += step; }
  phAdPred += (code & 8) ? -delta : delta;
  phAdPred = constrain(phAdPred, -32768, 32767);
  phAdIdx = constrain(phAdIdx + adIdx[code], 0, 88);
  return code;
}

static void phoneListenStart() {
  if(!micIs("I2S")) { phoneDoneScreen(PH_ICON_X, "CAN'T LISTEN", "Mic", "needs the digital mic", 4000); return; }
  if(!micI2SReady) { phoneDoneScreen(PH_ICON_X, "CAN'T LISTEN", "Mic", "is not working", 4000); return; }
  phListen = true;
  phListenAt = millis();
  phAudRead = micStWrite;
  phAdPred = 0; phAdIdx = 0; phAudSeq = 0;
  memset(phLevels, 0, sizeof(phLevels));
  phoneSend(String("listen") + PHONE_SEP + phKey);
  phoneShow(PU_LISTEN, 0, true);
  logPrint(F("[I] Phone: listening for a reply"));
}
static void phoneListenStop(bool keep) {
  if(!phListen) return;
  phListen = false;
  if(keep) { phoneSend("stop"); phWaitText = "Working it out..."; phoneShow(PU_WAIT, 15000, true); }
  else phoneSend("cancel");
}

//Sends what the mic has gathered. Packet: sequence, the encoder's starting state (so a lost packet
//costs only itself), then two samples a byte, low nibble first.
static void phoneAudioPump() {
  if(!phListen) return;
  if(!phoneLinked() || !phoneAudio) { phListen = false; return; }
  if(millis() - phListenAt > 20000) { phoneListenStop(true); return; }   //nobody talks for that long
  uint32_t lag = micStWrite - phAudRead;
  if(lag > 8000) { phAudRead = micStWrite - 1000; lag = 1000; }          //half a second behind: skip on
  int mtu = pServer->getPeerInfoByHandle(phoneConn).getMTU();
  int bytes = constrain(mtu - 3 - 4, 20, 500);
  uint32_t per = bytes * 2;
  static uint8_t pkt[504];
  for(int guard = 0; guard < 3 && lag >= per; guard++) {
    pkt[0] = phAudSeq;
    pkt[1] = phAdPred & 0xFF; pkt[2] = (phAdPred >> 8) & 0xFF; pkt[3] = phAdIdx;
    int32_t savePred = phAdPred; int saveIdx = phAdIdx;
    int peak = 0;
    for(uint32_t k = 0; k < per; k += 2) {
      int16_t a = micStRing[(phAudRead + k) % MICST_RING], b = micStRing[(phAudRead + k + 1) % MICST_RING];
      peak = max(peak, max(abs((int)a), abs((int)b)));
      pkt[4 + k / 2] = adEnc(a) | (adEnc(b) << 4);
    }
    if(!phoneAudio->notify(pkt, 4 + bytes, phoneConn)) { phAdPred = savePred; phAdIdx = saveIdx; return; } //full: try again next pass
    phAudSeq++;
    phAudRead += per;
    lag -= per;
    memmove(phLevels, phLevels + 1, sizeof(phLevels) - 1);
    phLevels[sizeof(phLevels) - 1] = (uint8_t)min(16, peak / 600);
  }
}

//--- the mask's own controls from the phone, for a phone that is not on the mask's WiFi
static String phStateSent;
static uint32_t phStateAt = 0;
static void phoneSendFaces() {
  String names[MAX_ANIMS]; int n;
  xSemaphoreTake(animQueueMutex, portMAX_DELAY);
  n = totalAnims;
  for(int i = 0; i < n; i++) names[i] = availAnims[i];
  xSemaphoreGive(animQueueMutex);
  int room = 120;                                 //what one notify carries: the link's size, less the header
  NimBLEServer *srv = NimBLEDevice::getServer();
  if(srv) room = max(20, (int)srv->getPeerInfoByHandle(phoneConn).getMTU() - 3 - 10);
  String chunk; bool first = true;
  for(int i = 0; i <= n; i++) {
    bool full = i < n && (int)(chunk.length() + names[i].length() + 1) > room;
    if(i == n || full) {
      phoneSend(String("faces") + PHONE_SEP + (first ? "1" : "0") + PHONE_SEP + (i == n ? "1" : "0") + PHONE_SEP + chunk);
      first = false; chunk = "";
    }
    if(i < n) chunk += names[i] + ";";
  }
}
static String phoneStateMsg() {
  xSemaphoreTake(animQueueMutex, portMAX_DELAY);
  String a = currentAnim;
  xSemaphoreGive(animQueueMutex);
  return String("state") + PHONE_SEP + a + PHONE_SEP + String(cfg.bVisor) + PHONE_SEP + (sleeping ? "1" : "0") +
         PHONE_SEP + (displayOn ? "1" : "0") + PHONE_SEP + (raveActive ? "1" : "0") + PHONE_SEP + (cfg.autoBriEna ? "1" : "0");
}
//M what value: the same things the app's header and home page do over the WiFi
static void phoneControl(String *f, int n) {
  const String &w = f[1];
  if(w == "get") { phoneSendFaces(); phoneSend(String("skip") + PHONE_SEP + cfg.faceSkip); phStateSent = ""; }
  else if(w == "skip" && n > 3 && animNameOk(f[2])) {   //skip name 1|0: in or out of the button's rotation
    String list = ";" + cfg.faceSkip + ";";
    list.replace(";" + f[2] + ";", ";");
    if(f[3] == "1") list += f[2] + ";";
    while(list.startsWith(";")) list.remove(0, 1);
    while(list.endsWith(";")) list.remove(list.length() - 1);
    cfg.faceSkip = list;
    cfg.save();
    phoneSend(String("skip") + PHONE_SEP + cfg.faceSkip);
  }
  else if(w == "face" && n > 2) {
    if(animNameOk(f[2]) && LittleFS.exists("/anims/" + f[2])) {
      xSemaphoreTake(animQueueMutex, portMAX_DELAY);
      animToLoad = f[2];
      xSemaphoreGive(animQueueMutex);
    }
  }
  else if(w == "next") doButtonAction("nextFace", "", -1);
  else if(w == "prev") doButtonAction("prevFace", "", -1);
  else if(w == "bright" && n > 2) {
    int v = f[2].toInt();
    if(v >= 0 && v <= 15) { cfg.bVisor = v; brightnessDirty = true; if(n > 3 && f[3] == "1") cfg.save(); }
  }
  else if(w == "sleep" && n > 2) sleepRequest = f[2] == "1" ? 1 : -1;
  else if(w == "display" && n > 2) { displayOn = f[2] == "1"; displayDirty = true; }
  else if(w == "rave" && n > 2 && visorType == "MAX72XX") { if(f[2] == "1") raveStartReq = true; else raveStopReq = true; }
  phStateAt = 0;                                  //answer with the new state straight away
}

//--- what the phone said
static void phoneHandle(const String &msg) {
  String f[10]; int n = 0, from = 0;
  for(int i = 0; i <= (int)msg.length() && n < 10; i++) {
    if(i == (int)msg.length() || msg[i] == PHONE_SEP) { f[n++] = msg.substring(from, i); from = i + 1; }
  }
  if(!n) return;
  char t = f[0].length() == 1 ? f[0][0] : 0;
  switch(t) {
    case 'C':                                     //C name: ringing
      phCallName = f[1]; phCallRinging = true; phCallActive = false; phRingAt = millis();
      if(phListen) phoneListenStop(false);
      phoneShow(PU_RING, 0);
      logPrint("[I] Phone: call from " + phCallName);
      break;
    case 'A':                                     //A name seconds: on a call (answered here or on the phone)
      phCallName = f[1]; phCallRinging = false; phCallActive = true;
      phCallStart = millis() - (uint32_t)f[2].toInt() * 1000UL;
      if(phoneUi == PU_RING || phoneUi == PU_NONE) phoneShow(PU_CALL, 6000, phoneOwned);
      break;
    case 'E':                                     //E: the call is over
      phCallRinging = phCallActive = false;
      if(phoneUi == PU_RING || phoneUi == PU_CALL) phoneShow(PU_NONE, 0);
      break;
    case 'T': {                                   //T key from body canReply: a text
      phTextRemove(f[1]);
      if(phTextCount == PH_TEXTS) phTextCount--;
      for(int i = phTextCount; i > 0; i--) phTexts[i] = phTexts[i - 1];
      phTexts[0] = {f[1], f[2], f[3], f[4] == "1"};
      phTextCount++;
      uint8_t u = phoneUi;
      if(!phoneOwned && (u == PU_NONE || u == PU_TEXT || u == PU_DONE || u == PU_LINKED || u == PU_CALL)) {
        phKey = f[1]; phFrom = f[2];
        phoneShow(PU_TEXT, 10000);
      }
      logPrint("[I] Phone: text from " + f[2]);
      break;
    }
    case 'X':                                     //X key: read or cleared on the phone
      phTextRemove(f[1]);
      if(phoneUi == PU_TEXT && phKey == f[1]) phoneShow(PU_NONE, 0);
      break;
    case 'R':                                     //R reply reply...: the quick replies
      phReplyCount = 0;
      for(int i = 1; i < n && phReplyCount < PH_REPLIES; i++) if(f[i].length()) phReplies[phReplyCount++] = f[i];
      break;
    case 'S':                                     //S text: what it heard
      if(phoneUi == PU_WAIT || phoneUi == PU_LISTEN) {
        phListen = false;
        phHeard = f[1];
        phoneShow(PU_CONFIRM, 30000, phoneOwned);
      }
      break;
    case 'F':                                     //F reason: something went wrong on the phone
      phListen = false;
      phoneDoneScreen(PH_ICON_X, "DIDN'T WORK", "", f[1], 5000);
      break;
    case 'M': if(n > 1) phoneControl(f, n); break; //M what value: a mask control
    case 'K':                                     //K to text: a reply went
      phTextRemove(phKey);
      phoneDoneScreen(PH_ICON_OK, "SENT", "to " + f[1], f[2], 3000);
      break;
  }
}

//--- the button, while the phone has something to say. Returns true if it used the press.
bool phoneWantsButton() { return phoneOwned && phoneUi != PU_NONE; }   //only once it was opened

void phoneButton(bool hold) {
  switch(phoneUi) {
    case PU_RING:
      if(hold) { phoneSend("decline"); phCallRinging = false; phoneDoneScreen(PH_ICON_X, "DECLINED", phCallName, "sending your auto-text", 4000); }
      else     { phoneSend("answer"); phCallRinging = false; phCallActive = true; phCallStart = millis(); phoneShow(PU_CALL, 6000, true); }
      break;
    case PU_CALL:
      if(hold) { phoneSend("hangup"); phCallActive = false; phoneDoneScreen(PH_ICON_PHONE, "CALL ENDED", phCallName, "", 2500); }
      else phoneShow(PU_NONE, 0);
      break;
    case PU_TEXT: {
      int i = phTextFind(phKey);
      bool can = i >= 0 && phTexts[i].canReply;
      if(!can) { phoneShow(PU_NONE, 0); break; }
      if(hold) phoneListenStart();
      else if(phReplyCount) { phPick = 0; phoneShow(PU_PICK, 20000, true); }
      else phoneListenStart();                    //no quick replies set up: speaking is the only way
      break;
    }
    case PU_PICK:
      if(hold) {
        phoneSend(String("reply") + PHONE_SEP + phKey + PHONE_SEP + phReplies[phPick]);
        phWaitText = "Sending..."; phoneShow(PU_WAIT, 10000, true);
      } else { phPick = (phPick + 1) % max(1, phReplyCount); phoneShow(PU_PICK, 20000, true); }
      break;
    case PU_LISTEN: phoneListenStop(true); break;
    case PU_WAIT: phoneSend("cancel"); phoneShow(PU_NONE, 0); break;
    case PU_CONFIRM:
      if(hold) { phoneSend("cancel"); phoneShow(PU_NONE, 0); }
      else {
        phoneSend(String("say") + PHONE_SEP + phKey + PHONE_SEP + phHeard);
        phWaitText = "Sending..."; phoneShow(PU_WAIT, 10000, true);
      }
      break;
    default:
      phoneShow(PU_NONE, 0);
  }
}

//The menu gesture, while the phone has something up: open it. False if there was nothing to open.
bool phoneGesture() {
  if(!cfg.phoneEna) return false;
  if(phCallRinging) { phoneShow(PU_RING, 0, true); return true; }
  if(phoneUi == PU_TEXT && phTextFind(phKey) >= 0) { phoneShow(PU_TEXT, 20000, true); return true; }
  if(phCallActive) { phoneShow(PU_CALL, 10000, true); return true; }
  return false;
}
//From the menu's text list: open that text as if it had just come in and been opened
void phoneOpenText(int i) {
  if(i < 0 || i >= phTextCount) return;
  phKey = phTexts[i].key; phFrom = phTexts[i].from;
  phoneShow(PU_TEXT, 20000, true);
}

//Tap-then-hold: close the menu if it is open, else open whatever the phone has on screen, else the menu
void menuGesture() {
  if(menuOpen) { menuClose(); return; }
  if(phoneOwned && phoneUi != PU_NONE) { phoneShow(PU_NONE, 0); return; }   //and it closes an opened reply
  if(phoneGesture()) return;
  if(!cfg.oledEna) return;                  //nothing to see it on
  menuOpenNow();
}

//Called from the face button's read: takes the press over entirely while the phone wants it
bool phoneButtonStep(bool pressed, bool released) {
  if(!phoneWantsButton() && !phBtnDown) return false;
  if(pressed) { phBtnDown = true; phBtnHoldDone = false; phBtnAt = millis(); }
  if(phBtnDown && !phBtnHoldDone && millis() - phBtnAt >= PH_HOLD_MS) { phBtnHoldDone = true; phoneButton(true); }
  if(released && phBtnDown) { phBtnDown = false; if(!phBtnHoldDone) phoneButton(false); }
  return true;
}

void phoneStep() {
  if(!cfg.phoneEna || !phoneMutex) return;
  if(phonePin && phoneUi != PU_PIN) phoneShow(PU_PIN, 60000);
  if(phoneUi == PU_PIN && !phonePin) phoneShow(PU_NONE, 0);
  if(phoneLinkedReq) {
    phoneLinkedReq = false;
    phHealthSent = healthEvTotal;               //what happened before it linked is not news
    phStateSent = "";
    if(phonePinAt && millis() - phonePinAt < 120000) phoneDoneScreen(PH_ICON_OK, "PHONE PAIRED", "Linked", "calls and texts come here", 4000);
    phonePinAt = 0;
    logPrint(F("[I] Phone: linked"));
  }
  if(phoneGoneReq) {
    phoneGoneReq = false;
    phListen = false; phCallRinging = phCallActive = false;
    if(phoneUi != PU_DONE && phoneUi != PU_NONE) phoneShow(PU_NONE, 0);
    logPrint(F("[I] Phone: link lost"));
  }
  for(int guard = 0; guard < 4; guard++) {
    String m;
    xSemaphoreTake(phoneMutex, portMAX_DELAY);
    bool got = phoneInCount > 0;
    if(got) { m = phoneInQ[phoneInHead]; phoneInQ[phoneInHead] = ""; phoneInHead = (phoneInHead + 1) % PHONE_INQ; phoneInCount--; }
    xSemaphoreGive(phoneMutex);
    if(!got) break;
    phoneHandle(m);
  }
  if(phCallRinging && millis() - phRingAt > 90000) { phCallRinging = false; if(phoneUi == PU_RING) phoneShow(PU_NONE, 0); }
  if(phoneUiUntil && millis() >= phoneUiUntil) {
    if(phoneUi == PU_LISTEN) phoneListenStop(false);
    phoneShow(phCallRinging ? PU_RING : PU_NONE, 0);
  }
  phoneAudioPump();
  //the mask's state, for the phone's controls: sent when it changes
  if(phoneLinked() && millis() - phStateAt > 400) {
    phStateAt = millis();
    String st = phoneStateMsg();
    if(st != phStateSent) { phStateSent = st; phoneSend(st); }
  }
  //health problems go to the phone too, so they reach someone even off the WiFi
  if(phoneLinked() && phHealthSent < healthEvTotal) {
    uint32_t fresh = min(healthEvTotal - phHealthSent, (uint32_t)healthEvCount);
    for(int i = fresh - 1; i >= 0; i--) {
      HealthEvent &e = healthEv[(healthEvNext + HEALTH_EVENTS - 1 - i) % HEALTH_EVENTS];
      phoneSend(String("health") + PHONE_SEP + (e.bad ? "1" : "0") + PHONE_SEP + e.text);
    }
    phHealthSent = healthEvTotal;
  }
}

//--- the screens
static void phIcon(uint8_t *buf, const uint8_t *ic, int x, int y) {
  for(int r = 0; r < 8; r++) for(int c = 0; c < 8; c++) if(ic[r] & (0x80 >> c)) healthPx(buf, x + c, y + r, true);
}
static void phCenter(uint8_t *buf, const String &s, int y, uint8_t size) {
  screenDrawText(buf, s, (128 - screenTextWidth(s, size)) / 2, y, size);
}
static void phHeader(uint8_t *buf, const uint8_t *ic, const String &title, const String &right) {
  phIcon(buf, ic, 1, 4);
  screenDrawText(buf, title, 13, 4, 1);
  if(right.length()) screenDrawText(buf, right, 127 - screenTextWidth(right, 1), 4, 1);
}
//Word wrap into at most maxLines lines; the last one ends in ... if the text did not fit
static int phWrap(const String &s, int width, uint8_t size, String *out, int maxLines) {
  int lines = 0; String line, word;
  String text = s + " ";
  for(int i = 0; i < (int)text.length() && lines < maxLines; i++) {
    char ch = text[i];
    if(ch != ' ' && ch != '\n') { word += ch; continue; }
    String t = line.length() ? line + " " + word : word;
    if(screenTextWidth(t, size) <= width) line = t;
    else {
      if(line.length()) out[lines++] = line;
      line = word;
      while(screenTextWidth(line, size) > width && line.length() > 1 && lines < maxLines) { //one long word: break it
        int k = line.length() - 1;
        while(k > 1 && screenTextWidth(line.substring(0, k), size) > width) k--;
        out[lines++] = line.substring(0, k);
        line = line.substring(k);
      }
    }
    word = "";
    if(ch == '\n' && lines < maxLines) { if(line.length()) out[lines++] = line; line = ""; }
  }
  bool cut = lines >= maxLines && line.length();
  if(lines < maxLines && line.length()) out[lines++] = line;
  if(cut || (lines == maxLines && word.length())) {
    String &l = out[maxLines - 1];
    while(l.length() && screenTextWidth(l + "...", size) > width) l.remove(l.length() - 1);
    l += "...";
  }
  return lines;
}

static void phoneDraw(uint8_t *buf) {
  memset(buf, 0, 1024);
  String L[3];
  switch(phoneUi) {
    case PU_PIN: {
      phHeader(buf, PH_ICON_PHONE, "PAIR A PHONE", "");
      char pin[8]; snprintf(pin, sizeof(pin), "%03lu %03lu", (unsigned long)(phonePin / 1000), (unsigned long)(phonePin % 1000));
      phCenter(buf, pin, 22, 2);
      phCenter(buf, "type this code", 44, 1);
      phCenter(buf, "on the phone", 55, 1);
      break;
    }
    case PU_RING:
      phHeader(buf, PH_ICON_PHONE, "INCOMING CALL", "");
      phCenter(buf, phCallName, 22, screenTextWidth(phCallName, 2) <= 126 ? 2 : 1);
      if(phoneOwned) { phCenter(buf, "press: answer", 44, 1); phCenter(buf, "hold: decline", 55, 1); }
      else phCenter(buf, "tap+hold: answer", 50, 1);
      break;
    case PU_CALL: {
      uint32_t s = (millis() - phCallStart) / 1000;
      char tm[12]; snprintf(tm, sizeof(tm), "%lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
      phHeader(buf, PH_ICON_PHONE, "ON CALL", tm);
      phCenter(buf, phCallName, 22, screenTextWidth(phCallName, 2) <= 126 ? 2 : 1);
      if(phoneOwned) { phCenter(buf, "press: hide", 44, 1); phCenter(buf, "hold: hang up", 55, 1); }
      else phCenter(buf, "tap+hold: hang up", 50, 1);
      break;
    }
    case PU_TEXT: {
      int i = phTextFind(phKey);
      if(i < 0) break;
      PhText &t = phTexts[i];
      String more = phTextCount > 1 ? "+" + String(phTextCount - 1) : "";
      int room = 127 - 13 - (more.length() ? screenTextWidth(more, 1) + 4 : 0);
      phIcon(buf, PH_ICON_MAIL, 1, 4);
      if(screenTextWidth(t.from, 2) <= room) screenDrawText(buf, t.from, 13, 0, 2);
      else { String n[1]; phWrap(t.from, room, 1, n, 1); screenDrawText(buf, n[0], 13, 4, 1); }
      if(more.length()) screenDrawText(buf, more, 127 - screenTextWidth(more, 1), 4, 1);
      int lines = phWrap(t.body, 126, 1, L, 3);
      for(int k = 0; k < lines; k++) screenDrawText(buf, L[k], 1, 19 + k * 10, 1);
      if(!phoneOwned) phCenter(buf, t.canReply ? "tap+hold: reply" : "tap+hold: dismiss", 55, 1);
      else phCenter(buf, t.canReply ? (phReplyCount ? "press:reply hold:speak" : "press: speak a reply") : "press: dismiss", 55, 1);
      break;
    }
    case PU_PICK: {
      String hdr = "REPLY TO " + phFrom;
      String cnt = String(phPick + 1) + "/" + String(phReplyCount);
      String h[1]; phWrap(hdr, 127 - 13 - screenTextWidth(cnt, 1) - 4, 1, h, 1);
      phHeader(buf, PH_ICON_MAIL, h[0], cnt);
      String r = phReplyCount ? phReplies[phPick] : String("");
      String big[3];
      int lines = phWrap(r, 126, 2, big, 3);
      if(lines == 1) phCenter(buf, big[0], 22, 2);
      else if(lines == 2) { phCenter(buf, big[0], 17, 2); phCenter(buf, big[1], 33, 2); }
      else { lines = phWrap(r, 126, 1, L, 3); for(int k = 0; k < lines; k++) phCenter(buf, L[k], 18 + k * 9, 1); }
      phCenter(buf, "press: next", 44, 1);
      phCenter(buf, "hold: send", 55, 1);
      break;
    }
    case PU_LISTEN:
      phHeader(buf, PH_ICON_MIC, "SPEAK YOUR REPLY", "");
      for(int i = 0; i < (int)sizeof(phLevels); i++) {
        int h = max(1, (int)phLevels[i]), x = 25 + i * 6;
        for(int y = 34 - h; y < 34 + h; y++) for(int c = 0; c < 4; c++) healthPx(buf, x + c, y, true);
      }
      phCenter(buf, "press when done", 55, 1);
      break;
    case PU_WAIT:
      phHeader(buf, PH_ICON_MAIL, "ONE MOMENT", "");
      phCenter(buf, phWaitText, 28, 1);
      phCenter(buf, "press: cancel", 55, 1);
      break;
    case PU_CONFIRM: {
      phHeader(buf, PH_ICON_MIC, "SEND THIS?", "");
      int lines = phWrap(phHeard.length() ? phHeard : String("(heard nothing)"), 126, 1, L, 3);
      for(int k = 0; k < lines; k++) phCenter(buf, L[k], 18 + k * 9, 1);
      phCenter(buf, "press: send", 46, 1);
      phCenter(buf, "hold: cancel", 56, 1);
      break;
    }
    case PU_DONE:
    case PU_LINKED: {
      phHeader(buf, phDoneIcon ? phDoneIcon : PH_ICON_OK, phDone[0], "");
      if(phDone[1].length()) phCenter(buf, phDone[1], 22, screenTextWidth(phDone[1], 2) <= 126 ? 2 : 1);
      int lines = phWrap(phDone[2], 126, 1, L, 2);
      for(int k = 0; k < lines; k++) phCenter(buf, L[k], (phDone[1].length() ? 44 : 26) + k * 10, 1);
      break;
    }
  }
}

//On the normal screen: an envelope while texts wait unread, and a handset during a call
static void phoneCorner(uint8_t *buf) {
  const uint8_t *ic = phCallActive ? PH_ICON_PHONE : (phTextCount ? PH_ICON_MAIL : nullptr);
  if(!ic) return;
  int x = healthAnyWarned() ? 108 : 119;
  for(int r = -1; r < 9; r++) for(int c = -1; c < 9; c++) healthPx(buf, x + c, 4 + r, false);
  phIcon(buf, ic, x, 4);
}

//--------------------------------//The settings menu on the inside screen, worked with the side button.
//Opened by tap-then-hold (or a remote button set to "Menu"). Inside it: press = next, hold = pick.
//It only covers the inside screen - the maw, boops, talking and the rest carry on underneath - and
//it closes itself after MENU_IDLE_MS untouched. Anything changed is saved when it closes.
enum { MP_MAIN, MP_TEXTS, MP_RAVE, MP_GAMES, MP_FEATURES, MP_BRIGHT };
enum { MI_TEXTS, MI_RAVE, MI_GAMES, MI_FEATURES, MI_BRIGHT, MI_DISPLAYS, MI_EXIT,
       MI_RAVE_GO, MI_RAVE_STYLE, MI_RAVE_MIC, MI_RAVE_CHEEK,
       MI_DINO, MI_SLOTS, MI_SPIN, MI_DEATH, MI_EGG,
       MI_F_BOOP, MI_F_COUNT, MI_F_RESET, MI_F_TILT, MI_F_TALK, MI_F_CHEEKS, MI_F_BLUSH,
       MI_BACK, MI_TEXT0 };                 //MI_TEXT0 + n: the nth text
#define MENU_IDLE_MS 20000
#define MENU_HOLD_MS 600
#define MENU_ROWS 4
uint8_t menuPage = MP_MAIN;
int menuCur = 0, menuTop = 0;
uint32_t menuTouched = 0, menuHintUntil = 0;
bool menuDirty = false, menuWas = false;
bool menuBtnDown = false, menuBtnHoldDone = false;
uint32_t menuBtnAt = 0;
String menuNote; uint32_t menuNoteUntil = 0;   //a word in the header after picking something
int menuArm = -1; uint32_t menuArmAt = 0;      //an item waiting for its second hold (Reset boops)
static bool menuArmed(int id) { return menuArm == id && millis() - menuArmAt < 3000; }

static int menuItems(uint8_t page, int *out) {
  int n = 0;
  bool maw = visorType == "MAX72XX";
  switch(page) {
    case MP_MAIN:
      if(cfg.phoneEna) out[n++] = MI_TEXTS;
      if(maw) out[n++] = MI_RAVE;
      out[n++] = MI_GAMES; out[n++] = MI_FEATURES; out[n++] = MI_BRIGHT; out[n++] = MI_DISPLAYS;
      out[n++] = MI_EXIT;
      break;
    case MP_TEXTS:
      for(int i = 0; i < phTextCount; i++) out[n++] = MI_TEXT0 + i;
      out[n++] = MI_BACK;
      break;
    case MP_RAVE:
      out[n++] = MI_RAVE_GO; out[n++] = MI_RAVE_STYLE; out[n++] = MI_RAVE_MIC; out[n++] = MI_RAVE_CHEEK; out[n++] = MI_BACK;
      break;
    case MP_GAMES:
      if(maw) { out[n++] = MI_DINO; out[n++] = MI_SLOTS; out[n++] = MI_SPIN; out[n++] = MI_DEATH; }
      out[n++] = MI_EGG; out[n++] = MI_BACK;
      break;
    case MP_FEATURES:
      //only what gets switched mid-wear; the set-and-forget ones (mouth bob, sleep, transitions...) stay on the web page
      out[n++] = MI_F_BOOP; out[n++] = MI_F_COUNT; out[n++] = MI_F_RESET; out[n++] = MI_F_TILT; out[n++] = MI_F_TALK;
      out[n++] = MI_F_CHEEKS; out[n++] = MI_F_BLUSH; out[n++] = MI_BACK;
      break;
  }
  return n;
}

static const char *onOff(bool b) { return b ? "ON" : "OFF"; }

static void menuLabel(int id, String &name, String &val) {
  val = "";
  if(id >= MI_TEXT0) {
    PhText &t = phTexts[id - MI_TEXT0];
    name = t.from + ": " + t.body;
    return;
  }
  switch(id) {
    case MI_TEXTS: name = "Texts"; val = phoneLinked() ? String(phTextCount) : String("no phone"); break;
    case MI_RAVE: name = "Rave mode"; val = raveActive ? "ON >" : ">"; break;
    case MI_GAMES: name = "Games & eggs"; val = ">"; break;
    case MI_FEATURES: name = "Features"; val = ">"; break;
    case MI_BRIGHT: name = "Brightness"; val = String(cfg.bVisor); break;
    case MI_DISPLAYS: name = "Panels"; val = onOff(displayOn); break;
    case MI_EXIT: name = "Exit"; break;
    case MI_BACK: name = "< Back"; break;
    case MI_RAVE_GO: name = "Rave"; val = raveActive ? "STOP" : "START"; break;
    case MI_RAVE_STYLE: name = "Style"; val = raveMode ? "SPECTRUM" : "VU BAR"; break;
    case MI_RAVE_MIC: name = "Use mic"; val = onOff(raveUseMic); break;
    case MI_RAVE_CHEEK: name = "Cheek meter"; val = onOff(cfg.stripRaveEna); break;
    case MI_DINO: name = "Dino game"; val = "PLAY"; break;
    case MI_SLOTS: name = "Slot machine"; val = "PLAY"; break;
    case MI_SPIN: name = "Boop to spin"; val = onOff(slotTable || slotTableReq == 1); break;
    case MI_DEATH: name = "Low battery"; val = "FAKE IT"; break;
    case MI_EGG: name = String(cfg.eggPresses) + " taps"; val = cfg.eggAction == "dino" ? "DINO" : cfg.eggAction == "slots" ? "SLOTS" : "OFF"; break;
    case MI_F_BOOP: name = "Boop"; val = onOff(cfg.boopEna); break;
    case MI_F_COUNT: name = "Boop counter"; val = onOff(cfg.boopCountEna); break;
    case MI_F_RESET: name = "Reset boops"; val = menuArmed(MI_F_RESET) ? "HOLD AGAIN" : String(cfg.boopCount); break;
    case MI_F_TILT: name = "Tilt faces"; val = onOff(cfg.tiltEna); break;
    case MI_F_TALK: name = "Talk mouth"; val = onOff(cfg.speechEna); break;
    case MI_F_CHEEKS: name = "Cheek lights"; val = onOff(cfg.stripEna); break;
    case MI_F_BLUSH: name = "Blush"; val = onOff(cfg.stripBlushEna); break;
  }
}

static void menuGo(uint8_t page) {
  menuPage = page;
  menuCur = 0; menuTop = 0;
}

void menuOpenNow() {
  menuOpen = true;
  menuGo(MP_MAIN);
  menuTouched = millis();
  menuHintUntil = millis() + 3000;
  menuNote = ""; menuArm = -1;
  logPrint(F("[I] Menu: open"));
}

void menuClose() {
  if(!menuOpen) return;
  menuOpen = false;                         //menuBtnDown stays: the press that closed it is still the menu's
  if(menuDirty) { menuDirty = false; cfg.save(); }
  logPrint(F("[I] Menu: closed"));
}

static void menuSay(const String &s) { menuNote = s; menuNoteUntil = millis() + 1500; }

static void menuToggle(bool &b) { b = !b; menuDirty = true; }

static void menuPick() {
  int items[24]; int n = menuItems(menuPage, items);
  if(menuPage == MP_BRIGHT) {                 //done editing: back on the Brightness line
    menuGo(MP_MAIN);
    int m[24]; int k = menuItems(MP_MAIN, m);
    for(int i = 0; i < k; i++) if(m[i] == MI_BRIGHT) menuCur = i;
    return;
  }
  if(!n) return;
  int id = items[constrain(menuCur, 0, n - 1)];
  if(id >= MI_TEXT0) { int i = id - MI_TEXT0; menuClose(); phoneOpenText(i); return; }
  switch(id) {
    case MI_TEXTS:
      if(!phoneLinked() && !phTextCount) { menuSay("NO PHONE"); break; }
      if(!phTextCount) { menuSay("NO TEXTS"); break; }
      if(phTextCount == 1) { menuClose(); phoneOpenText(0); break; }
      menuGo(MP_TEXTS); break;
    case MI_RAVE: menuGo(MP_RAVE); break;
    case MI_GAMES: menuGo(MP_GAMES); break;
    case MI_FEATURES: menuGo(MP_FEATURES); break;
    case MI_BRIGHT: menuPage = MP_BRIGHT; break;
    case MI_DISPLAYS: displayOn = !displayOn; displayDirty = true; break;
    case MI_EXIT: menuClose(); break;
    case MI_BACK: { uint8_t from = menuPage; menuGo(MP_MAIN);
      int m[24]; int k = menuItems(MP_MAIN, m);               //land back on the item you came in by
      int want = from == MP_TEXTS ? MI_TEXTS : from == MP_RAVE ? MI_RAVE : from == MP_GAMES ? MI_GAMES : MI_FEATURES;
      for(int i = 0; i < k; i++) if(m[i] == want) menuCur = i;
      break; }
    case MI_RAVE_GO: if(raveActive) raveStopReq = true; else raveStartReq = true; menuSay(raveActive ? "STOPPING" : "STARTING"); break;
    case MI_RAVE_STYLE: raveModeReq = raveMode ? 0 : 1; break;
    case MI_RAVE_MIC: raveMicReq = raveUseMic ? 0 : 1; break;
    case MI_RAVE_CHEEK: menuToggle(cfg.stripRaveEna); break;
    case MI_DINO: menuClose(); dinoStartReq = true; logPrint(F("[I] Menu: dino")); break;
    case MI_SLOTS: menuClose(); slotStartReq = true; logPrint(F("[I] Menu: slot machine")); break;
    case MI_SPIN: slotTableReq = (slotTable || slotTableReq == 1) ? 0 : 1; break;
    case MI_DEATH: menuClose(); deathStartReq = true; logPrint(F("[I] Menu: low battery (not really)")); break;
    case MI_EGG:
      cfg.eggAction = cfg.eggAction == "slots" ? "dino" : cfg.eggAction == "dino" ? "none" : "slots";
      menuDirty = true; break;
    case MI_F_BOOP: menuToggle(cfg.boopEna); break;
    case MI_F_COUNT: menuToggle(cfg.boopCountEna); break;
    case MI_F_RESET:                            //two holds in a row, so a stray one can't wipe the count
      if(!menuArmed(MI_F_RESET)) { menuArm = MI_F_RESET; menuArmAt = millis(); break; }
      menuArm = -1; cfg.boopCount = 0; boopCountDirty = false; menuDirty = true; menuSay("RESET");
      logPrint(F("[I] Menu: boop counter reset")); break;
    case MI_F_TILT: menuToggle(cfg.tiltEna); break;
    case MI_F_TALK: menuToggle(cfg.speechEna); break;
    case MI_F_CHEEKS: menuToggle(cfg.stripEna); break;
    case MI_F_BLUSH: menuToggle(cfg.stripBlushEna); break;
  }
}

static void menuNext() {
  menuArm = -1;                               //moving off it cancels a half-done reset
  if(menuPage == MP_BRIGHT) {                 //editing the number: a press is one step up, round again after 15
    cfg.bVisor = (cfg.bVisor + 1) % 16;
    brightnessDirty = true; menuDirty = true;
    return;
  }
  int items[24]; int n = menuItems(menuPage, items);
  if(n) menuCur = (menuCur + 1) % n;
}

//The button while the menu is open. Returns true if it used the press.
bool menuButtonStep(bool pressed, bool released) {
  if(!menuOpen && !menuBtnDown) return false;
  if(pressed) { menuBtnDown = true; menuBtnHoldDone = false; menuBtnAt = millis(); menuTouched = millis(); }
  if(menuBtnDown && !menuBtnHoldDone && millis() - menuBtnAt >= MENU_HOLD_MS) {
    menuBtnHoldDone = true; menuTouched = millis();
    if(menuOpen) menuPick();
  }
  if(released && menuBtnDown) {
    menuBtnDown = false; menuTouched = millis();
    if(!menuBtnHoldDone && menuOpen) menuNext();
  }
  return true;
}

void menuStep() {
  if(menuOpen && millis() - menuTouched > MENU_IDLE_MS) menuClose();
}

//One row: the selected one is drawn white with the words cut out of it
static void menuRow(uint8_t *buf, int y, const String &name, const String &val, bool sel) {
  static uint8_t tmp[1024];
  memset(tmp, 0, sizeof(tmp));
  int vw = val.length() ? screenTextWidth(val, 1) + 4 : 0;
  String nm = name;
  if(screenTextWidth(nm, 1) > 122 - vw) {      //too long: cut it at a whole letter and say so
    while(nm.length() > 1 && screenTextWidth(nm + "...", 1) > 122 - vw) nm.remove(nm.length() - 1);
    nm.trim();
    nm += "...";
  }
  screenDrawText(tmp, nm, 3, y + 2, 1);
  if(val.length()) screenDrawText(tmp, val, 125 - screenTextWidth(val, 1), y + 2, 1);
  if(sel) {
    for(int yy = y; yy < y + 12 && yy < 64; yy++) for(int x = 0; x < 128; x++) healthPx(buf, x, yy, true);
    for(int i = 0; i < 1024; i++) buf[i] ^= tmp[i];
  } else {
    for(int i = 0; i < 1024; i++) buf[i] |= tmp[i];
  }
}

void menuDraw(uint8_t *buf) {
  memset(buf, 0, 1024);
  if(menuPage == MP_BRIGHT) {
    screenDrawText(buf, "BRIGHTNESS", 1, 4, 1);
    String r = "of 15";
    screenDrawText(buf, r, 127 - screenTextWidth(r, 1), 4, 1);
    String v = String(cfg.bVisor);
    screenDrawText(buf, v, (128 - screenTextWidth(v, 3)) / 2, 20, 3);
    for(int i = 0; i <= 15; i++) {             //a little bar of where it is
      int x = 4 + i * 8;
      for(int yy = 46; yy < 50; yy++) for(int c = 0; c < 6; c++) healthPx(buf, x + c, yy, i <= cfg.bVisor);
      if(i > cfg.bVisor) { healthPx(buf, x, 46, true); healthPx(buf, x + 5, 46, true); healthPx(buf, x, 49, true); healthPx(buf, x + 5, 49, true); }
    }
    String h = "press: up   hold: done";
    screenDrawText(buf, h, (128 - screenTextWidth(h, 1)) / 2, 55, 1);
    return;
  }
  int items[24]; int n = menuItems(menuPage, items);
  if(menuCur >= n) menuCur = max(0, n - 1);
  if(menuCur < menuTop) menuTop = menuCur;
  if(menuCur >= menuTop + MENU_ROWS) menuTop = menuCur - MENU_ROWS + 1;
  //the yellow strip: where you are, or how to work it for the first few seconds
  String title = menuPage == MP_TEXTS ? "TEXTS" : menuPage == MP_RAVE ? "RAVE MODE" : menuPage == MP_GAMES ? "GAMES & EGGS" :
                 menuPage == MP_FEATURES ? "FEATURES" : "MENU";
  if(millis() < menuHintUntil) title = "press:next  hold:pick";
  else if(menuNote.length() && millis() < menuNoteUntil) title = title + "  " + menuNote;
  screenDrawText(buf, title, 1, 4, 1);
  if(millis() >= menuHintUntil) {
    String pos = String(menuCur + 1) + "/" + String(n);
    screenDrawText(buf, pos, 127 - screenTextWidth(pos, 1), 4, 1);
  }
  for(int r = 0; r < MENU_ROWS && menuTop + r < n; r++) {
    String name, val;
    menuLabel(items[menuTop + r], name, val);
    menuRow(buf, 16 + r * 12, name, val, menuTop + r == menuCur);
  }
  if(menuTop > 0) healthPx(buf, 127, 17, true);                 //a dot when there is more above
  if(menuTop + MENU_ROWS < n) healthPx(buf, 127, 62, true);     //and below
}

void screenPush();

void screenTick() {
  if(slotActive && !menuOpen) return;      //the slot machine draws the screen itself while it spins
  if(screenReloadReq) {                    //a new layout was just saved from the designer
    screenReloadReq = false;
    screenLoadLayout();
    screenPrevValid = false;
    screenManualPage = 0;
    screenTakeoverPage = -1;
    logPrint("[I] Screen layout reloaded, " + String(screenElementCount()) + " elements on " +
             String(screenPageCount()) + " page" + (screenPageCount() == 1 ? "" : "s"));
  }
  if(oledBrightReq && oledInitDone) {
    oledBrightReq = false;
    oled.oledBright(cfg.bOled);
  }
  if(oledFlipReq && oledInitDone) {        //screen turned the other way up
    oledFlipReq = false;
    oled.setFlip(cfg.oledFlip);
    screenPrevValid = false;
    raveScreenDrawn = false;
    if(!screenHasLayout() && cfg.oledEna) { //the original screen doesn't redraw itself
      oled.speak(speaking);
      oled.writeSet(1);
      if(currentAnim.endsWith(".json")) oled.writeAnim(currentAnim.substring(0, currentAnim.length() - 5));
    }
  }
  if(!cfg.oledEna || !oledInitDone) return;
  //The menu, unless a call is ringing or the phone has been opened: those go over it
  if(menuOpen && !phCallRinging && !phoneOwned) {
    if(millis() - lastScreenDraw < 150) return;
    lastScreenDraw = millis();
    menuDraw(screenBuf);
    if(!menuWas) screenPrevValid = false;
    menuWas = true;
    screenPush();
    return;
  }
  if(menuWas) {                            //it just closed: the normal screen comes back whole
    menuWas = false;
    screenPrevValid = false;
    raveScreenDrawn = false;
    lastScreenDraw = 0;
    if(!screenHasLayout()) oledFlipReq = true;
    if(slotActive) return;
  }
  if(phoneUi != PU_NONE) {                 //a call, a text, a pairing code: over everything else
    if(millis() - lastScreenDraw < 150) return;
    lastScreenDraw = millis();
    phoneDraw(screenBuf);
    if(!phoneUiWas) screenPrevValid = false;
    phoneUiWas = true;
    screenPush();
    return;
  }
  if(phoneUiWas) {                         //it just went: the normal screen has to come back whole
    phoneUiWas = false;
    screenPrevValid = false;
    raveScreenDrawn = false;
    lastScreenDraw = 0;
    if(!screenHasLayout()) oledFlipReq = true;   //the original screen only redraws itself when told to
  }
  if(raveActive) {                         //RAVE MODE: its own screen, once a second
    raveScreen();
    return;
  }
  if(!screenHasLayout()) return;
  //A few times a second is plenty, and the screen shares I2C with the sensors. The unset clock
  //blinks on a 600 ms beat, so while it is blinking the draw has to come round faster than that or
  //it would stop on whichever half it last drew.
  unsigned long drawEvery = clockKnown() ? 400 : 200;
  if(healthMsgPending || (healthMsgUntil && millis() >= healthMsgUntil)) drawEvery = 0;   //take the message down on time
  if(millis() - lastScreenDraw < drawEvery) return;
  lastScreenDraw = millis();
  ScreenData d;
  d.face = currentAnim.endsWith(".json") ? currentAnim.substring(0, currentAnim.length() - 5) : currentAnim;
  d.wifiName = cfg.wifiName;
  d.boops = cfg.boopCount;
  d.wifiClients = WiFi.softAPgetStationNum();
  d.ip = staJoined ? WiFi.localIP().toString() : String("");
  d.brightness = visorBright();
  d.uptime = millis() / 1000;
  d.tempC = temperatureRead();
  d.closeness = boopSignal();
  d.boopThresh = cfg.boopThresh;
  d.shade = shadeNow;
  d.shadeNeed = cfg.boopShade;
  d.booping = booping;
  d.sleeping = sleeping;
  d.displayOn = displayOn;
  d.tilt = tiltInitDone;
  d.boopSensor = ToFInitDone;
  d.clockMins = clockMinutesNow();
  d.clock24 = clockIs24;
  d.micLevel = cfg.speechEna ? micVolume : 0;
  d.micTrig = cfg.spTrig;
  d.speaking = cfg.speechEna && speaking;   //speaking is what actually moves the mouth
  //milestoneBoop stays set until the next ordinary boop, so on its own it would pin the page up
  //forever. The counter pop is the celebration: bound it to that, and the page's own linger then
  //carries it a moment further, the same way the boop page does.
  d.milestone = milestoneBoop && boopPhase() >= 0;
  if(visorType == "MAX72XX") {           //the panels as they are lit, for the half-face widget
    for(int p = 0; p < MATRIXESNUM && p < 14; p++) {
      uint64_t w = 0;
      for(int r = 0; r < 8; r++) for(int c = 0; c < 8; c++)
        if(mx.getPoint(r, c + p * 8)) w |= 1ULL << (r * 8 + c);
      d.panels[p] = w;
    }
  }
  //Pick the page. A page with a condition wins while that condition holds, and keeps the screen for
  //its linger time afterwards, so a boop page does not vanish the instant the paw lifts.
  int page = -1;
  for(int i = 0; i < screenPageCount(); i++) {
    uint8_t show = screenPageShow(i);
    if(show == PAGE_ALWAYS) continue;
    bool on = (show == PAGE_BOOPED && d.booping) || (show == PAGE_NOTBOOPED && !d.booping) ||
              (show == PAGE_SLEEPING && d.sleeping) || (show == PAGE_AWAKE && !d.sleeping) ||
              (show == PAGE_DISPLAYSOFF && !d.displayOn) ||
              (show == PAGE_SPEAKING && d.speaking) || (show == PAGE_NOTSPEAKING && !d.speaking) ||
              (show == PAGE_MILESTONE && d.milestone);
    if(on) {
      page = i;
      screenTakeoverPage = i;
      screenTakeoverUntil = millis() + screenPageHold(i);
      break;
    }
  }
  if(page < 0 && screenTakeoverPage >= 0 && millis() < screenTakeoverUntil) {
    page = screenTakeoverPage;         //condition ended, but it lingers a moment
  } else if(page < 0) {
    screenTakeoverPage = -1;
    //The rotation: step through the always pages on the timer, if one is set
    int alwaysCount = 0;
    for(int i = 0; i < screenPageCount(); i++) if(screenPageShow(i) == PAGE_ALWAYS) alwaysCount++;
    if(alwaysCount > 1 && screenCycleSecs() > 0 &&
       millis() - screenCycleAt >= (unsigned long)screenCycleSecs() * 1000UL) {
      screenCycleAt = millis();
      screenManualPage++;
    }
    if(alwaysCount <= 0) page = 0;     //every page is conditional: fall back to the first
    else {
      screenManualPage %= alwaysCount;
      int seen = 0;
      for(int i = 0; i < screenPageCount(); i++) {
        if(screenPageShow(i) != PAGE_ALWAYS) continue;
        if(seen == screenManualPage) { page = i; break; }
        seen++;
      }
    }
  }
  if(page < 0) page = 0;
  screenShownPage = page;

  screenRender(screenBuf, d, page);
  healthOverlay(screenBuf);
  phoneCorner(screenBuf);
  screenPush();
}

//--------------------------------//The inside screen's sender, on the other core
//Sending pixels is slow - a whole screen is about 30 ms of I2C at 400 kHz - and it used to happen
//right in the loop that also draws the fourteen panels, so a big redraw held the face up. Now the
//loop only works out which rows changed and hands a copy over; this task, on core 0 beside WiFi
//and Bluetooth, does the slow part, and the loop never waits for the screen.
//The sensors on the same two wires stay safe: Wire holds its own lock for each transaction, so a
//boop reading at worst waits for the few bytes the screen is in the middle of sending. And the
//screen itself is locked inside oled.cpp, so the loop changing its brightness never lands halfway
//through a send.
static uint8_t screenOut[128 * 8];        //the copy being handed over
static uint8_t screenOutDirty = 0;        //bit n: page n still has to go
static portMUX_TYPE screenOutMux = portMUX_INITIALIZER_UNLOCKED;

//Each run of changed rows is sent on its own rather than everything between the first and the
//last. A clock at the top and a bar at the bottom both moving is otherwise indistinguishable from
//the whole screen changing, and costs just as much.
static void screenSendPages(const uint8_t *buf, uint8_t dirty) {
  uint32_t t0 = micros();
  if(dirty == 0xFF) oled.blit(buf);
  else for(int pg = 0; pg < 8; ) {
    if(!((dirty >> pg) & 1)) { pg++; continue; }
    int run = pg;
    while(run < 8 && ((dirty >> run) & 1)) run++;
    oled.blitPages(buf, pg, run - 1);
    pg = run;
  }
  uint32_t dt = micros() - t0;
  if(dt > screenSendMaxUs) screenSendMaxUs = dt;
}

static void screenTask(void *) {
  static uint8_t buf[128 * 8];
  for(;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    portENTER_CRITICAL(&screenOutMux);
    uint8_t dirty = screenOutDirty;
    screenOutDirty = 0;
    if(dirty) memcpy(buf, screenOut, sizeof(buf));
    portEXIT_CRITICAL(&screenOutMux);
    //A new picture handed over while this one is going just waits for the next turn, and only
    //the newest copy is ever sent: a slow screen drops frames, it never falls behind.
    if(dirty) screenSendPages(buf, dirty);
  }
}

static void screenTaskStart() {
  if(screenTaskH) return;
  //Priority 1, under WiFi and Bluetooth: it spends nearly all its time waiting on the wire anyway
  if(xTaskCreatePinnedToCore(screenTask, "screen", 4096, nullptr, 1, &screenTaskH, 0) != pdPASS) {
    screenTaskH = nullptr;
    logPrint(F("[E] Screen sender did not start; the screen is sent from the loop instead"));
  }
}

void screenSend(uint8_t pages) {
  if(!pages) return;
  if(!screenTaskH) { screenSendPages(screenBuf, pages); return; }   //no sender: the old way
  portENTER_CRITICAL(&screenOutMux);
  memcpy(screenOut, screenBuf, sizeof(screenOut));
  screenOutDirty |= pages;
  portEXIT_CRITICAL(&screenOutMux);
  xTaskNotifyGive(screenTaskH);
}

void screenPush() {
  //Only the rows that actually changed go down the wire
  if(!screenPrevValid) {                 //first draw after a reload: send the lot
    memcpy(screenPrev, screenBuf, sizeof(screenBuf));
    screenPrevValid = true;
    screenSend(0xFF);
    return;
  }
  uint8_t dirty = 0;
  for(int pg = 0; pg < 8; pg++)
    if(memcmp(screenBuf + pg * 128, screenPrev + pg * 128, 128) != 0) dirty |= 1 << pg;
  if(!dirty) return;                     //nothing changed: don't push pixels at all
  memcpy(screenPrev, screenBuf, sizeof(screenBuf));
  screenSend(dirty);
}

void loop() {
  if(otaRebootAt && millis() >= otaRebootAt) { //an update was accepted: restart into it
    ESP.restart();
  }
  if(!otaConfirmed && millis() > 30000) { //30 s running without falling over: keep this firmware
    otaConfirmed = true;
    esp_ota_img_states_t otaState;
    if(esp_ota_get_state_partition(esp_ota_get_running_partition(), &otaState) == ESP_OK &&
       otaState == ESP_OTA_IMG_PENDING_VERIFY) {
      esp_ota_mark_app_valid_cancel_rollback();
      logPrint(F("[I] New firmware confirmed"));
    }
  }
  autoBrightnessStep();
  sleepEaseStep();
  wakeFlickStep();
  staStep();
  screenTick();
  stripStep();
  if(brightnessDirty && visorType == "MAX72XX") {
    brightnessDirty = false;
    if(transPhase == 0 && wakeFlickPhase == 0) mx.control(MD_MAX72XX::INTENSITY, visorBright()); //a transition or warm-up owns the intensity
  }
  if(displayDirty && wakeFlickPhase != 0) wakeFlickEnd(); //turning the displays on or off cuts the warm-up short
  if(displayDirty && visorType == "MAX72XX" && !blanking) { //from /display: MAX7219 shutdown turns the LEDs off but keeps the picture
    displayDirty = false;
    mx.control(MD_MAX72XX::SHUTDOWN, displayOn ? MD_MAX72XX::OFF : MD_MAX72XX::ON);
    logPrint(displayOn ? F("[I] Displays on") : F("[I] Displays off"));
  }
  if(transPhase != 0 && visorType == "MAX72XX" && millis()-transLastStep >= transStepMs) { //face transition
    transLastStep = millis();
    if(transPhase == 1) {
      if(transLevel > 0) {
        mx.control(MD_MAX72XX::INTENSITY, --transLevel);
      } else { //dark: swap now. loadAnim() resets the frame index and asks for an instant redraw.
        if(transAnim != "") {
          if(sleeping) { sleeping = false; wakeAnim = ""; stillSince = millis(); } //picking a face wakes it, and stays on that face
          loadAnim(transAnim,"");
          wasTilt = false;
          booping = false;
          transAnim = "";
        }
        if(transPost != "") { loadAnim("POSTAnimLoad",transPost); transPost = ""; }
        transPhase = 2;
      }
    } else {
      if(transLevel < visorBright()) {
        mx.control(MD_MAX72XX::INTENSITY, ++transLevel);
      } else {
        transPhase = 0;
        brightnessDirty = true; //hand the panels back to the normal brightness path
      }
    }
  }
  loopCount++; //loop() runs per second, shown by the homepage system monitor
  if(millis() - loopRateStart >= 1000) {
    loopsPerSec = loopCount;
    loopCount = 0;
    loopRateStart = millis();
  }
  //--------------------------------//EAR Leds render
  if(earPresent) {
    if(earsNow->type == 0) { //custom
      if(lastMillsEars+earsNow->frames[currentEarsFrame].timespan <= millis() || instantReload) {
        currentEarsFrame++;
        lastMillsEars = millis();
        if(currentEarsFrame == earsNow->numOfFrames) { currentEarsFrame = 0; } //loop back to first frame if last frame
        for(int y = 0; y < earLedsNum; y++) { earLeds[y] = earsNow->frames[currentEarsFrame].ledColor[y]; } //set ear leds
        FdisplayEar = true;
      }
    } else if (earsNow->type == 1) { //rainbow
      fill_rainbow(pixelBuffer, 4, millis()/cfg.rbSpeed, 255/cfg.rbWidth);
      if(earLedsNum == 74) {
        for(int x = 0;x<earLedsNum;x++) {
          if(x<16) {
            earLeds[x] = pixelBuffer[0];
            earLeds[x+37] = pixelBuffer[0];
          } else if(x<28) {
            earLeds[x] = pixelBuffer[1];
            earLeds[x+37] = pixelBuffer[1];
          } else if(x<36) {
            earLeds[x] = pixelBuffer[2];
            earLeds[x+37] = pixelBuffer[2];
          } else if(x==36) {
            earLeds[x] = pixelBuffer[3];
            earLeds[x+37] = pixelBuffer[3];
          }
        }
      } else {
        for(int x = 0;x<earLedsNum;x++) {
          earLeds[x] = pixelBuffer[0];
        }
      }
      FdisplayEar = true;
    } else if (earsNow->type == 2) { //white_noise
      memset(noiseData, 0, earLedsNum);
      fill_raw_noise8(noiseData, earLedsNum, 2, 0, 50, millis()/4);
      for(int x = 0;x<earLedsNum;x++) {
        earLeds[x] = ColorFromPalette(blackWhite, noiseData[x]);
      }
      FdisplayEar = true;
    } else if (earsNow->type == 3 && earLedsNum == 74) { //corner_sabers - only 74 led mode
      if(lastFLED+cfg.rbSpeed < millis()) {
        lastFLED = millis();
        startIndex++;
        int tempIndex = startIndex;
        for(int x = 0;x<18;x++) {
          pixelBuffer[x] = ColorFromPalette(RainbowStripeColors_p, tempIndex, 255, NOBLEND);
          tempIndex+=3;
        }
        for(int x = 0;x<9;x++) {
          for(int y = 0;y<lookupDiag1[x].size();y++) {
            earLeds[lookupDiag2[x][y]-1] = pixelBuffer[x];
            earLeds[lookupDiag1[x][y]+36] = pixelBuffer[x];
          }
        }
        FdisplayEar = true;
      }
    } else if (earsNow->type == 4) { //custom_glow
      fill_rainbow(pixelBuffer, 4, millis()/cfg.rbSpeed, 255/cfg.rbWidth);
      for(int y = 0; y < earLedsNum; y++) {
        if(earsNow->frames[0].ledColor[y] == 0) {
          earLeds[y] = 0x000000;
        } else {
          earLeds[y] = pixelBuffer[0];
        }
      }
      FdisplayEar = true;
    } else if (earsNow->type == 5) {} //none
  }

  //--------------------------------//VISOR+BLUSH Leds render
  dinoStep();                              //while a game is running it owns the panels
  slotTick();                              //as does the slot machine
  deathStep();                             //and so does the fake low-battery death
  if(!dinoActive && !slotActive && !deathActive && visorNow->frames && (visorNow->type == 0 || (visorNow->type == 1 && visorType == "MAX72XX"))) { //custom
    if(blinkHoldsFace()) {                 //the mask is doing the blinking: sit on the resting frame
      if(currentVisorFrame != blinkRestFrame || instantReload) {
        currentVisorFrame = blinkRestFrame;
        lastMillsVisor = millis();
        setAllVisor(visorLedsNEW,0,currentVisorFrame);
        instantReload = false;
      }
    } else if(lastMillsVisor+visorNow->frames[currentVisorFrame].timespan <= millis() || instantReload) {
      currentVisorFrame++;
      lastMillsVisor = millis();
      if(currentVisorFrame == visorNow->numOfFrames) {
        currentVisorFrame = 0;
        if(visorThen != "") { //one pass done: queue the face this animation hands over to
          xSemaphoreTake(animQueueMutex, portMAX_DELAY);
          animToLoad = visorThen;
          xSemaphoreGive(animQueueMutex);
          visorThen = "";
        }
      }
      setAllVisor(visorLedsNEW,0,currentVisorFrame); //set visor leds
      if(blushPresent) {
        for(int x = 0; x<blushLedsNum; x++) { blushLeds[x] = visorNow->frames[currentVisorFrame].ledsBlush[x]; } //set blush leds
        FdisplayBlush = true;
      }
      instantReload = false;
    }
  } else if (visorNow->type == 1 && visorType == "WS2812") { //all_rainbow
    if(lastMillsVisor+visorNow->frames[currentVisorFrame].timespan <= millis() || instantReload) {
      currentVisorFrame++;
      lastMillsVisor = millis();
      if(currentVisorFrame == visorNow->numOfFrames) { currentVisorFrame = 0; }
      instantReload = false;
    }
    fill_rainbow(visorPixelBuffer, 1, millis()/cfg.rbSpeed, 128/cfg.rbWidth);
    setAllVisor(visorLeds,((long)visorPixelBuffer[0].r << 16) | ((long)visorPixelBuffer[0].g << 8 ) | (long)visorPixelBuffer[0].b,currentVisorFrame);
    if(blushPresent) {
      for(int x = 0; x<blushLedsNum; x++) { blushLeds[x] = visorNow->frames[currentVisorFrame].ledsBlush[x]; } //set blush leds
      FdisplayBlush = true;
    }
  }

  //--------------------------------//MOUTH BOB
  //The frame often doesn't change for seconds at a time, so the redraw has to be asked for
  //here rather than waiting for the next frame.
  if(!dinoActive && visorNow && (visorNow->type == 0 || (visorNow->type == 1 && visorType == "MAX72XX"))) {
    bool wantUp = cfg.bobEna && (millis() % bobPeriod) < bobLift;
    //Blink, when the mask is the one doing it. Random gaps: a blink on a metronome reads as
    //mechanical. Never while asleep (the eyes are already shut) or mid-dip between faces.
    uint8_t wantBlink = blinkStep;
    if(cfg.blinkMode == "blink" && blinkHoldsFace() && !sleeping && transPhase == 0) {
      if(blinkStep == 0) {
        if(nextBlinkAt == 0) nextBlinkAt = millis() + random(2500, 7000);
        else if(millis() >= nextBlinkAt) { wantBlink = 1; blinkStepAt = millis(); }
      } else if(millis() - blinkStepAt >= BLINK_STEP_MS) {
        blinkStepAt = millis();
        //Count 1..6 straight through and let drawStep below fold it: 1,2,3 close the lids, then
        //4,5,6 draw as 3,2,1 to open them, holding a moment at the bottom.
        //This used to turn the counter around at 4 instead of counting on, which left it ticking
        //3,4,3,4 forever - and since both of those draw as 3, the eyes shut to a line, stopped
        //changing, and so stopped being redrawn at all.
        wantBlink = blinkStep + 1;
        if(wantBlink > 6) {
          wantBlink = 0;
          //Now and then, blink twice. A second blink a tenth of a second behind the first is what
          //reads as alive; a single blink on a timer, however random the gap, still reads as a
          //machine ticking. blinkPaired makes sure a pair is a pair and never a stutter of three.
          if(blinkPaired) {
            blinkPaired = false;
            nextBlinkAt = millis() + random(2500, 7000);
          } else if(cfg.blinkDoublePct > 0 && (int)random(0, 100) < cfg.blinkDoublePct) {
            blinkPaired = true;
            nextBlinkAt = millis() + random(90, 190);   //the gap inside a pair, not between blinks
          } else {
            nextBlinkAt = millis() + random(2500, 7000);
          }
        }
      }
    } else if(blinkStep != 0) {
      wantBlink = 0;                       //mode changed or the face took over: open the eyes again
      blinkPaired = false;                 //and don't owe a second blink from before
    }
    uint8_t drawStep = wantBlink <= 3 ? wantBlink : (uint8_t)(7 - wantBlink); //4,5,6 reopen as 3,2,1
    uint8_t lastDraw = blinkStep <= 3 ? blinkStep : (uint8_t)(7 - blinkStep);
    int bphase = boopPhase();
    if(wantUp != bobUp || bphase != lastBoopPhase || drawStep != lastDraw) {
      bobUp = wantUp;
      lastBoopPhase = bphase;
      blinkStep = wantBlink;
      setAllVisor(visorLedsNEW,0,currentVisorFrame);
    } else {
      blinkStep = wantBlink;
    }
  }

  //--------------------------------//TILT
  //--------------------------------//Boop proximity, on its own fast timer
  //Read at BOOP_POLL_MS rather than with the rest, because this is the one that decides how quickly
  //a boop registers. The light channel integrates for about 100 ms (ATIME 0xDB) so reading it
  //faster gains nothing, and the tilt sensor has no need to be quick - both stay where they were.
  if(lastProxAt+BOOP_POLL_MS<=millis()) {
    lastProxAt = millis();
    if(boopIsApds() && ToFInitDone) {
      int prox = boopReadProx();
      if(prox < 0) {
        if(++apdsFails >= 10) {
          apdsFails = 0;
          ToFInitDone = false;
          logPrint(F("[E] Boop sensor stopped responding"));
        }
      } else {
        apdsFails = 0;
        if(prox != boopLastRaw) { boopLastRaw = prox; boopVaryAt = millis(); boopStuck = false; }
        if(boopFloor < 0) {                    //first reading: prime the median and the resting level
          for(int i = 0; i < 5; i++) boopRawBuf[i] = prox;
          boopFloor = prox;
        }
        //Median of the last five: a stray spike or two can't move it. Three was tried first and still
        //let about one false boop through every six minutes in simulation; five let none through at
        //any threshold, and still catches a 0.3 s tap every time.
        boopRawBuf[boopRawIdx] = prox;
        boopRawIdx = (boopRawIdx + 1) % 5;
        int sorted5[5];
        memcpy(sorted5, boopRawBuf, sizeof(sorted5));
        for(int i = 1; i < 5; i++) {           //insertion sort, five numbers
          int v = sorted5[i], j = i - 1;
          while(j >= 0 && sorted5[j] > v) { sorted5[j + 1] = sorted5[j]; j--; }
          sorted5[j + 1] = v;
        }
        apdsprox = sorted5[2];
        //Track the resting level. It follows a weaker reflection down quickly and creeps up slowly
        //with drift, so a boop - a fast rise - is never mistaken for drift. It holds still during a
        //boop, so a paw left on the visor isn't soaked into it.
        //Still tracked on the old 100 ms cadence even though the reading is now faster. These
        //coefficients are per-sample, so running them at 30 ms would make the resting level creep
        //three times quicker in real time and start soaking up the very boop it is meant to ignore.
        if(!booping && millis() - lastFloorAt >= 100) {
          lastFloorAt = millis();
          if(apdsprox < boopFloor) boopFloor += (apdsprox - boopFloor) * 0.3f;
          else boopFloor += (apdsprox - boopFloor) * 0.01f;
        }
      }
    }
  }

  //--------------------------------//I2C sensors: light and tilt, every 100 ms on the loop task
  if(lastMillsTilt+100<=millis()) {
    lastMillsTilt = millis();
    if(boopIs("APDS9930") && ToFInitDone) {    //every 100 ms, to catch a paw's shadow as it arrives
      alsCh0 = apds9930Read16(0x14);
      alsCh1 = apds9930Read16(0x16);
      if(alsCh0 >= 0 && alsCh0 != boopLastAls) { boopLastAls = alsCh0; boopVaryAt = millis(); boopStuck = false; }
      //While the panels are blanked for a light reading, and just after, the reading is the room
      //without the panels: not a shadow, and not what normal looks like with them on.
      if(alsCh0 >= 0 && !blanking && millis() >= alsSkipUntil) {
        //the live reading for auto-brightness, held still while something is near the visor
        if(ambientLive < 0) ambientLive = alsCh0;
        else if(!booping && boopSignal() <= cfg.boopThresh / 2) ambientLive += (alsCh0 - ambientLive) * 0.05f;
        if(lightNormal < 0) lightNormal = alsCh0;
        shadeNow = lightNormal > 0 ? constrain((int)(100.0f * (1.0f - alsCh0 / lightNormal)), 0, 100) : 0;
        shadeBuf[shadeIdx] = shadeNow;
        shadeIdx = (shadeIdx + 1) % 10;
        //Hold normal still during a boop and while something is near, so a paw isn't soaked into it
        if(!booping && boopSignal() <= cfg.boopThresh / 2) {
          if(alsCh0 > lightNormal) lightNormal += (alsCh0 - lightNormal) * 0.3f;
          else lightNormal += (alsCh0 - lightNormal) * 0.02f;
        }
      }
    }
    if(tiltInitDone) {
      if(readAccel()) imuFails = 0;
      else if(++imuFails >= 10) { //a second of silence: hand it to the retry rather than sit there
        imuFails = 0;
        tiltInitDone = false;
        logPrint(F("[E] Tilt sensor stopped responding"));
      }
      if(cfg.sleepEna && cfg.sleepMins > 0) { //left alone for long enough? sleep. Moved? wake up.
        //One threshold can't do both jobs: staying asleep wants a generous one, waking up wants a
        //touchy one. So while it's asleep, half the setting is enough and 2 readings (200 ms) do it.
        float tol = sleeping ? cfg.sleepTol * 0.5f : cfg.sleepTol;
        uint8_t need = sleeping ? 2 : 3;
        if(fabs(accelX-stillX) > tol || fabs(accelY-stillY) > tol || fabs(accelZ-stillZ) > tol) {
          if(++moveSamples >= need) { //a single noisy reading isn't movement; a few in a row is
            stillX = accelX; stillY = accelY; stillZ = accelZ;
            stillSince = millis();
            moveSamples = 0;
            if(sleeping) setSleeping(false);
          }
        } else {
          moveSamples = 0;
          if(!sleeping && millis()-stillSince > (unsigned long)cfg.sleepMins * 60000UL) {
            setSleeping(true);
          }
        }
      } else {
        stillSince = millis();
      }
      if(cfg.tiltEna) {
        //How far the head has leaned along each taught direction, as a fraction of the way to it.
        //This used to match the reading against each taught point inside a tolerance box, which
        //meant leaning FURTHER than taught fell out of the box and cancelled the face. A projection
        //keeps rising as you lean, so leaning harder can only ever hold the tilt.
        float fSide  = tiltFraction(accelX,accelY,accelZ, cfg.tiltX,cfg.tiltY,cfg.tiltZ,   cfg.neutralX,cfg.neutralY,cfg.neutralZ);
        float fSide2 = tiltFraction(accelX,accelY,accelZ, cfg.tilt2X,cfg.tilt2Y,cfg.tilt2Z, cfg.neutralX,cfg.neutralY,cfg.neutralZ);
        //Which way the head is actually leaning decides the face; how far along decides whether it
        //counts. Picking on the fraction alone got this wrong: each fraction is measured against
        //its own taught distance, so a short taught direction scores high from a big lean in a
        //roughly similar one, and leaning to one side fired the up face.
        float gSide  = tiltAlign(accelX,accelY,accelZ, cfg.tiltX,cfg.tiltY,cfg.tiltZ,   cfg.neutralX,cfg.neutralY,cfg.neutralZ);
        float gSide2 = tiltAlign(accelX,accelY,accelZ, cfg.tilt2X,cfg.tilt2Y,cfg.tilt2Z, cfg.neutralX,cfg.neutralY,cfg.neutralZ);
        float align = gSide, best = fSide;
        //aTilt/tilt* is the left lean and aTilt2/tilt2* the right, named that way on the page.
        //Which is which is only ever decided by the position you teach each button, so the
        //stored keys keep their old names rather than churning every config file.
        String face = cfg.aTilt, which = F("left");
        if(gSide2 > align) { align = gSide2; best = fSide2; face = cfg.aTilt2; which = F("right"); }
        //Leaning somewhere nothing was taught should do nothing rather than pick the nearest guess
        if(!wasTilt && align >= 0.5f && best >= cfg.tiltTrig) {
          logPrint("[I] Tilt: " + which + " (" + String((int)(best * 100)) + "% of the way)");
          //Leaning during a boop: the face to come back to is the one from before the boop, not the
          //boop face, and the boop face stays until the paw goes
          oldanim = booping ? boopoldanim : currentAnim;
          wasTilt = true;
          tiltFace = face;
          tiltChange = millis();
          if(!booping) loadAnim(face,"");
        //Lets go a good way below the trigger so it cannot chatter on the boundary, and still
        //gives up after revertTilt in case the sensor or the taught positions have drifted.
        } else if (wasTilt && (best < cfg.tiltTrig * 0.7f || tiltChange+revertTilt<millis())) {
          tiltEnd();
        }
      } else if(wasTilt) {
        tiltEnd();                       //switched off mid-lean: don't leave the tilt face up
      }
    }
    //the retry that used to live here was gated on Tilt being switched on, so a sensor knocked
    //loose stayed lost until it was. It runs unconditionally now, further down with the boop one.
  }

  //looptime = micros();
  //--------------------------------//SPEECH Detection
  if(cfg.speechEna && !prevSpeechEna) {     //just switched on, or booted with it on
    if(micIs("I2S") && !micI2SReady) {       //wired up since the last try?
      micI2SReady = micI2SBegin();
      if(!micI2SReady) logPrint(F("[E] Digital mic did not start; check BCLK, DOUT and LRCL"));
    }
    startMicCal();
  }
  prevSpeechEna = cfg.speechEna;
  if(micCalReq) {
    micCalReq = false;
    if(cfg.speechEna) startMicCal();
  }
  if(micLoudReq) {
    micLoudReq = false;
    if(cfg.speechEna) startMicLoud();
  }
  if(micTestReq) {
    micTestReq = false;
    if(cfg.speechEna) startMicTest();
  }
  if(phraseRequest >= 0) {                 //from the page or a button bound to a phrase
    int slot = phraseRequest;
    phraseRequest = -1;
    showPhrase(slot);
  }
  //Who reads the mic. Normally Speech, if it is on. While rave runs the maw is rave's and Speech
  //cannot show anything, so the mic is read only if rave's Use mic is on - with it off, not one
  //sample is pulled, whatever Speech says. A calibration asked for by hand still gets to listen.
  bool micCalibrating = cfg.speechEna && (micCalUntil || micLoudUntil || micTestPhase == 1 || micTestPhase == 2);
  //A page listening over WiFi is its own reason to read the mic, whatever Speech and rave are doing.
  //micStreamPump() runs first so a socket that has just opened is already on by the time the mic is
  //read, rather than losing the first pass.
  micStreamPump();
  bool micWanted = (raveActive ? (raveUseMic || micCalibrating) : cfg.speechEna) || micStreamOn;
  if(micWanted) {
    micCollect();

    if(millis() - micWinStart >= MIC_WINDOW_MS && micWinMax > MIC_WIN_HIGH) {
      micWinStart = millis();
      int swing = micWinMax - micWinMin;   //peak to peak: the resting level cancels out of a difference
      raveSwingIn = swing;
      micRawMid = (micWinMax + micWinMin) / 2;
      finalMicAvg = micRawMid;             //shown on the page as raw; near zero on a digital mic
      //Analog clipping is the signal hitting the ends of the ADC's range. A digital mic has no gain
      //to misjudge, so there is nothing to clip and nothing to warn about.
      bool clipping = micIs("ANALOG") && (micWinMax >= 4000 || micWinMin <= 60);
      micWinMin = MIC_WIN_LOW;
      micWinMax = MIC_WIN_HIGH;
      if(swing > micSwing) micSwing += (swing - micSwing) * 0.6f;   //rise with the voice
      else micSwing += (swing - micSwing) * 0.25f;                  //fall back a little slower

      if(micCalUntil) {                    //Measure silence: the quietest window is the room's floor
        if(micSwing < micCalFloor) micCalFloor = micSwing;
        if(millis() >= micCalUntil) finishMicCal();
      }
      if(micLoudUntil) {                   //Measure loud: the biggest window while you talk
        if(micSwing > micLoudPeak) micLoudPeak = micSwing;
        if(clipping) micLoudClipped = true;
        if(millis() >= micLoudUntil) finishMicLoud();
      }
      if(micTestPhase == 1) {
        if(micSwing < micTestQuiet) micTestQuiet = micSwing;
        if(millis() >= micTestQuietUntil) { micTestPhase = 2; logPrint(F("[I] Mic test: now talk")); }
      } else if(micTestPhase == 2) {
        if(micSwing > micTestLoud) micTestLoud = micSwing;
        if(millis() >= micTestTalkUntil) {
          micTestPhase = 3;
          logPrint("[I] Mic test: quiet " + String((int)micTestQuiet) + ", talking " + String((int)micTestLoud));
        }
      }

      float above = micSwing - micNoise;
      if(above < 0) above = 0;
      micVolume = constrain((int)(above * 100.0f / (float)max(20, cfg.spMax) + 0.5f), 0, 100);

      if(cfg.speechEna && micVolume > cfg.spTrig) {
        if(!speaking) {
          speaking = true;
          if(oledLegacy()) {
            oled.speak(true);
          }
          logPrint(F("[I] Speak"));
        }
      } else {
        if(speaking) {
          logPrint(F("[I] unSpeak"));
          speaking = false;
          if(oledLegacy()) {
            oled.speak(false);
          }
          if(visorNow->type == 0 || (visorNow->type == 1 && visorType == "MAX72XX")) {
            setAllVisor(visorLedsNEW,0,currentVisorFrame);
          }
        }
      }

      laskSpeakCheck = millis();
    }

    if(laskSpeakAnim+60<=millis() && speaking) {
      if(visorNow->type == 0 || (visorNow->type == 1 && visorType == "MAX72XX")) { //custom
        setAllVisor(visorLedsNEW,0,currentVisorFrame);
        laskSpeakAnim = millis();
      }
    }
  }

  //Rave mode: requests from the page, then a frame every RAVE_FRAME_MS
  if(raveModeReq >= 0) { raveMode = (uint8_t)raveModeReq; raveModeReq = -1; }
  if(raveMicReq >= 0) {
    bool want = raveMicReq;
    raveMicReq = -1;
    if(want != raveUseMic) {
      raveUseMic = want;
      if(raveActive) {
        raveReset();
        if(raveUseMic && micIs("I2S") && !micI2SReady) micI2SReady = micI2SBegin();
        logPrint(raveUseMic ? F("[I] Rave mode: mic on") : F("[I] Rave mode: mic off"));
      }
    }
  }
  if(raveStopReq) { raveStopReq = false; raveStartReq = false; if(raveActive) raveStop(); }
  if(raveStartReq) { raveStartReq = false; if(!raveActive) raveStart(); }
  if(raveActive && millis() - raveLastFrame >= RAVE_FRAME_MS) {
    //How late this frame is: the number that says whether anything is holding the maw up
    if(raveLastFrame) raveGapMax = max(raveGapMax, millis() - raveLastFrame);
    raveLastFrame = millis();
    if(!raveUseMic) raveComputeSynth();
    else if(raveMode == 0) raveComputeVu();
    else raveComputeSpectrum();
    raveScreenNote();
    if(raveFaceDrawable()) setAllVisor(visorLedsNEW, 0, currentVisorFrame);
  }
  //Serial.println(">SPK1:"+String(micros()-looptime));

  //--------------------------------//Single button: each of short press, double press and hold does
  //whatever Settings says. Defaults are what the button always did: short = next face, hold = displays.
  hwBtn.loop();
  menuStep();
  if(phoneButtonStep(hwBtn.isPressed(), hwBtn.isReleased())) {   //an opened call or reply has the button
    btnHeld = false;
    btnWaitingSingle = false;
    menuBtnDown = false;                   //a text opened from the menu: its release is the phone's to ignore
  } else if(menuButtonStep(hwBtn.isPressed(), hwBtn.isReleased())) {   //so does the menu, while it is open
    btnHeld = false;
    btnWaitingSingle = false;
  } else {
  if(hwBtn.isPressed()) {
    //Pressed again within BTN_TAPHOLD_GAP of letting go: if this one is held, it is the menu gesture
    btnTapHold = btnLastRelease && millis() - btnLastRelease <= BTN_TAPHOLD_GAP;
    btnTapRel = btnLastRelease;
    btnPressTime = millis();
    btnHeld = true;
    btnLongDone = false;
  }
  if(btnHeld && !btnLongDone && btnTapHold && millis() - btnPressTime >= BTN_TAPHOLD_MS) {
    btnLongDone = true;                    //tap, then hold: the menu, or the text/call on screen
    btnWaitingSingle = false;              //the tap was only the first half of the gesture
    btnTapUndo();
    menuGesture();
  }
  if(btnHeld && !btnLongDone && !btnTapHold && millis()-btnPressTime >= (unsigned long)max(200, cfg.btnHoldMs)) {
    btnLongDone = true;                    //fires while still held down, so it feels immediate
    btnWaitingSingle = false;              //a hold is not the first half of a double press
    doButtonAction(cfg.btnHold, cfg.btnHoldFace, cfg.btnHoldPhrase);
  }
  if(hwBtn.isReleased()) {
    btnHeld = false;
    btnLastRelease = btnLongDone ? 0 : millis();   //a hold is never the tap of a tap-then-hold
    if(!btnLongDone) {
      //A burst of quick presses is the easter egg. It is counted here rather than made to wait,
      //so every press still does its normal job the instant you let go - the button stays as
      //sharp as it was. The face the burst flicked through is undone when the egg ends, because
      //the face remembered is the one from before the first press of the burst.
      bool eggFired = false;
      if(!dinoActive && !slotActive) {
        if(millis() - eggLastPress > EGG_GAP_MS) { eggPressCount = 0; eggBackTo = baseFace(); }
        eggLastPress = millis();
        eggPressCount++;
        if(cfg.eggAction != "none" && cfg.eggPresses >= 2 && eggPressCount >= cfg.eggPresses) {
          eggPressCount = 0;
          btnWaitingSingle = false;        //whatever this press was for, the egg takes it
          eggFired = true;
          if(cfg.eggAction == "dino") { dinoStartReq = true; logPrint(F("[I] Easter egg: dino")); }
          else slotStart(eggBackTo);
        }
      }
      if(eggFired) {
      } else if(cfg.btnDouble == "none") {
        btnTapNote();
        doButtonAction(cfg.btnShort, cfg.btnShortFace, cfg.btnShortPhrase); //nothing to wait for
      } else if(btnWaitingSingle && millis() - btnFirstRelease <= BTN_DOUBLE_MS) {
        btnWaitingSingle = false;          //second press inside the window
        doButtonAction(cfg.btnDouble, cfg.btnDoubleFace, cfg.btnDoublePhrase);
      } else {
        btnWaitingSingle = true;           //might be the first of two: hold it briefly
        btnFirstRelease = millis();
      }
    }
  }
  //The single press only fires once the double-press window has passed without a second press
  if(btnWaitingSingle && millis() - btnFirstRelease > BTN_DOUBLE_MS) {
    btnWaitingSingle = false;
    btnTapNote();
    doButtonAction(cfg.btnShort, cfg.btnShortFace, cfg.btnShortPhrase);
  }
  }

  //--------------------------------//Look for the boop sensor, Boop switched on or not.
  //setup() starts it either way so the reading can be checked while calibrating, so the retry
  //has to work either way too - otherwise wiring the sensor in does nothing until Boop is
  //turned on, with no hint as to why. The bus is scanned at the same time: if 0x39 answers but
  //the sensor still won't start, the module is a clone the library's ID check rejects.
  if(boopCalRequest) { //from /boopcal: average a handful of readings with nothing near the visor
    boopCalRequest = false;
    if(boopIsApds() && ToFInitDone) {
      long sum = 0; int taken = 0;
      for(int i = 0; i < 16; i++) {
        int v = boopReadProx();
        if(v >= 0) { sum += v; taken++; }
        delay(6);
      }
      if(taken > 0) {
        cfg.boopBase = sum / taken;
        boopFloor = cfg.boopBase;              //start tracking from here
        cfg.save();
        logPrint("[I] Boop resting level set to " + String(cfg.boopBase) + " of 255");
      }
    }
  }

  healthStep();
  phoneStep();
  i2cScanStep();
  if(i2cFresh) { //a sensor that has stopped answering is marked missing, so the retries restart it
    i2cFresh = false;
    if(ToFInitDone && i2cFound.indexOf("0x39") < 0) {
      ToFInitDone = false;
      logPrint("[E] Boop sensor gone from the bus; I2C has: " + i2cFound);
    }
    if(tiltInitDone && i2cFound.indexOf("0x68") < 0 && i2cFound.indexOf("0x69") < 0) {
      tiltInitDone = false;
      logPrint("[E] Tilt sensor gone from the bus; I2C has: " + i2cFound);
    }
    if(oledInitDone && cfg.oledEna && i2cFound.indexOf("0x3c") < 0) {
      oledInitDone = false;                 //gone from the bus: the retry below brings it back
      logPrint("[E] Inside screen gone from the bus; I2C has: " + i2cFound);
    }
  }

  if(!tiltInitDone && lastImuRetry+5000<=millis()) { //plugged back in? pick it up without a restart
    lastImuRetry = millis();
    health[HP_TILT].retries++;
    tiltInitDone = imuBegin();
    if(tiltInitDone) tiltVaryAt = millis();   //a fresh window before it can be called frozen again
    if(tiltInitDone) logPrint(F("[I] Tilt sensor back"));
  }

  if(boopIsApds() && !ToFInitDone && lastApdsRetry+5000<=millis()) {
    lastApdsRetry = millis();
    health[HP_BOOP].retries++;
    ToFInitDone = boopSensorStart();
    if(ToFInitDone) boopVaryAt = millis();
    if(ToFInitDone) logPrint("[I] Boop sensor found; I2C: " + i2cFound);
    else logPrint("[E] Boop sensor not starting; I2C has: " + i2cFound);
  }

  //looptime = micros();
  //--------------------------------//BOOP Detection; 14-800uS
  if(booping && !cfg.boopEna) {            //switched off mid-boop: don't leave the boop face up
    logPrint(F("[I] Boop off: back to the face"));
    booping = false;
    endBoop();
    boopBackFace();
  }
  if(lastBoopCheck+BOOP_POLL_MS<=millis() && cfg.boopEna) {
    if(boopIs("KY-032")) {
      digitalWrite(T_en, HIGH);
      delayMicroseconds(210);
      if(booping == false && !digitalRead(T_in)) {
        delayMicroseconds(395);
        if(!digitalRead(T_in)) {
          logPrint(F("[I] IR BOOP"));
          booping = true;
          countBoop();
          boopoldanim = currentAnim;
          loadAnim(boopFaceNow(),"");
          lastMillsBoop = millis();
        }
        digitalWrite(T_en, LOW);
      } else if(booping == true && lastMillsBoop+1000<millis() && digitalRead(T_in)) {
        digitalWrite(T_en, LOW);
        logPrint(F("[I] IR unBOOP"));
        booping = false;
        endBoop();
        boopBackFace();
      }
    } else if (boopIs("Capac")) {
      if(booping == false && digitalRead(T_in)) {
        delayMicroseconds(395);
        if(digitalRead(T_in)) {
          logPrint(F("[I] Touch BOOP"));
          booping = true;
          countBoop();
          boopoldanim = currentAnim;
          loadAnim(boopFaceNow(),"");
          lastMillsBoop = millis();
        }
      } else if(booping == true && lastMillsBoop+1000<millis() && !digitalRead(T_in)) {
        logPrint(F("[I] Touch unBOOP"));
        booping = false;
        endBoop();
        boopBackFace();
      }
    } else if (boopIsApds()) {
      if(ToFInitDone) {
        //apdsprox is read every BOOP_POLL_MS in the proximity section above.
        //cfg.boopConfirm checks in a row to start a boop and BOOP_RELEASE to end one, so stray
        //readings do neither. Release is a good way under the trigger, so it can't chatter.
        //Release is a good way under the trigger, so it can't chatter at the boundary.
        int sig = boopSignal();
        if(booping == false) {
          boopUnder = 0;
          boopOver = (sig > cfg.boopThresh) ? min(boopOver + 1, cfg.boopConfirm) : 0;
          if(boopOver == 0) boopIgnoreLogged = false;
          //With light to block, it also needs a shadow in the last second. Still over but no shadow
          //stays waiting rather than resetting, so a shadow arriving a moment later still counts.
          bool shadowOk = !cfg.boopLightEna || !boopIs("APDS9930") || lightNormal < LIGHT_MIN || shadeRecent() >= cfg.boopShade;
          if(boopOver >= cfg.boopConfirm && !shadowOk && !boopIgnoreLogged) {
            boopIgnoreLogged = true;
            boopsIgnored++;
            logPrint("[I] Boop ignored: signal " + String(sig) + " but only " + String(shadeRecent()) + "% shade");
          }
          if(boopOver >= cfg.boopConfirm && shadowOk) {
            boopOver = 0;
            boopIgnoreLogged = false;
            logPrint("[I] BOOP (signal " + String(sig) + " over " + String(cfg.boopThresh) + ", " + String(shadeRecent()) + "% shade)");
            booping = true;
            countBoop();
            boopoldanim = currentAnim;
            loadAnim(boopFaceNow(),"");
            lastMillsBoop = millis();
          }
        } else if(lastMillsBoop+1000<millis()) {
          boopUnder = (sig < (cfg.boopThresh * 3) / 5) ? boopUnder + 1 : 0;
          //Still "booped" after 8 s almost always means the resting level moved - a visor shifted, or
          //it warmed up - rather than a real paw. Let go and take this as the new resting level, or
          //it would stay latched and no real boop could ever register.
          bool stuck = millis() - lastMillsBoop > 8000;
          if(boopUnder >= BOOP_RELEASE || stuck) {
            if(stuck) {
              boopFloor = apdsprox;
              logPrint(F("[I] Boop held 8 s: taking that as the new resting level"));
            } else {
              logPrint(F("[I] ToF unBOOP"));
            }
            boopUnder = 0;
            booping = false;
            endBoop();
            boopBackFace();
          }
        }
      }
    } else if (boopIs("VL53L1X")) {
      if(ToFInitDone) {
        int16_t distance = -1;
        if (vl53.dataReady()) {
          distance = vl53.distance();
        }
        if(booping == false && distance < cfg.boopThresh && distance != -1) {
          logPrint(F("[I] ToF BOOP"));
          booping = true;
          countBoop();
          boopoldanim = currentAnim;
          loadAnim(boopFaceNow(),"");
          lastMillsBoop = millis();
        } else if(booping == true && lastMillsBoop+1000<millis() && distance > cfg.boopThresh && distance != -1) {
          logPrint(F("[I] ToF unBOOP"));
          booping = false;
          endBoop();
          boopBackFace();
        }
      } else {
        Wire.beginTransmission(0x29);
        if(Wire.endTransmission() != 0) {
          cfg.boopEna = false;
          logPrint(F("[E] An Error has occurred while finding VL53L1X chip!"));
        } else {
          if(!vl53.begin()){
            cfg.boopEna = false;
            logPrint(F("[E] An Error has occurred while initializing VL53L1X chip!"));
          } else {
            if (!vl53.startRanging()) {
              cfg.boopEna = false;
              logPrint(F("[E] An Error has occurred while starting ranging with VL53L1X chip!"));
            } else {
              ToFInitDone = true;
              vl53.setTimingBudget(50);
            }
          }
        }
      }
    }
    lastBoopCheck=millis();
  }
  //Serial.println(">BP:"+String(micros()-looptime));

  //--------------------------------//OLED routine, ~~10ms qwq~~, 1-5ms.. eh better
  if(oledLegacy() && !slotActive && vaStatLast+1000<millis()) {
    //looptime = micros();
    if(INApresent) {
      oled.writeINA(ina219.getBusVoltage_V(),ina219.getCurrent_mA());
    }
    if(cfg.bleEna) {
      if(pServer->getConnectedCount() == 0) {
        remoteSign = !remoteSign;
        oled.remote(remoteSign);
      } else if (pServer->getConnectedCount() > 0 && remoteSign == false) {
        oled.remote(true);
        remoteSign = true;
      }
    } else if (!cfg.bleEna && remoteSign) {
      oled.remote(false);
      remoteSign = false;
    }
    vaStatLast = millis();
    //Serial.println(">OLED:"+String(micros()-looptime));
  }
  if (!oledInitDone && cfg.oledEna && millis() - lastOledRetry >= 5000) {
    lastOledRetry = millis();
    if(!oled.init(oledAddr,cfg.bOled,INApresent)) {
      health[HP_SCREEN].retries++;          //kept on: it is tried again in five seconds
    } else {
      if(health[HP_SCREEN].st == 2) logPrint(F("[I] Inside screen back"));
      oledInitDone = true;               //switched on from the page: fill the screen straight away
      oled.setFlip(cfg.oledFlip);
      screenPrevValid = false;
      if(!screenHasLayout()) {
        oled.speak(false);
        oled.writeSet(1);
        if(currentAnim.endsWith(".json")) oled.writeAnim(currentAnim.substring(0, currentAnim.length() - 5));
      }
    }
  } else if (oledInitDone && !cfg.oledEna) { //switched off from the page
    oled.off();
    oledInitDone = false;
  }

  if((FdisplayEar || FdisplayBlush || FdisplayVisor) ) {
    if(visorType == "WS2812") {
      if(FdisplayVisor) {
        if(visorNow->type == 0) {
          if(FADESTEPS == 0) { //just fading
            memcpy(visorLeds, visorLedsNEW, sizeof(CRGB) * visorLedsNum);
            ledController[0]->showLeds(cfg.bVisor);
            FdisplayVisor = false;
          } else if(fadeTime + (visorLedsNum*0.03) < millis()) {
            for (uint16_t i = 0; i < visorLedsNum; i++) {
              visorLeds[i] = blend(visorLeds[i], visorLedsNEW[i], (currFade * 255) / FADESTEPS);
            }
            ledController[0]->showLeds(cfg.bVisor); //visor
            currFade++;
            if(currFade > FADESTEPS) {
              memcpy(visorLeds, visorLedsNEW, sizeof(CRGB) * visorLedsNum);
              FdisplayVisor = false;
              currFade = 1;
            }
          }
          /*for (uint8_t step = 1; step <= FADESTEPS; step++) {
            for (uint16_t i = 0; i < visorLedsNum; i++) {
              visorLeds[i] = blend(visorLeds[i], visorLedsNEW[i], (step * 255) / FADESTEPS);
            }
            ledController[0]->showLeds(cfg.bVisor); //visor
            delay(21); 
          }
          memcpy(visorLeds, visorLedsNEW, sizeof(CRGB) * visorLedsNum);
          FdisplayVisor = false;*/
        } else {
          ledController[0]->showLeds(cfg.bVisor);
          FdisplayVisor = false;
        }
      }
    } else if (visorType == "MAX72XX") {
      if(FdisplayVisor) {
        if(cfg.bVisor > 15) { cfg.bVisor = 15;}
        if(transPhase == 0 && wakeFlickPhase == 0) mx.control(MD_MAX72XX::INTENSITY, visorBright()); //a transition or warm-up owns the intensity
        mx.control(MD_MAX72XX::UPDATE, MD_MAX72XX::ON);
        mx.control(MD_MAX72XX::UPDATE, MD_MAX72XX::OFF);
        FdisplayVisor = false;
        //The startup bar's own frame is in the chips now, so it is safe to light the panels. Held
        //dark until this point so the face that setup draws first is never seen. The timeout is a
        //safety net: if the bar never starts - no maw panels, say - the mask must not stay dark.
        if(bootBarBlanked && (currentAnim == "POSTAnimLoad" || millis() - bootBlankAt > 4000)) {
          bootBarBlanked = false;
          for(int p = 0; p < MATRIXESNUM; p++) mx.control((uint8_t)p, MD_MAX72XX::SHUTDOWN, MD_MAX72XX::OFF);
        }
        if(bootFlickPending) { //the face is in the panels now: warm them up over the top of it
          bootFlickPending = false;
          wakeFlickBegin();
        }
      }
    }
    if(blushPresent && useRGBblush) {
      for(int i = 0; i < blushLedsNum; i++) {
        uint32_t temp = blushLeds[i].r;
        blushLeds[i].r = blushLeds[i].g;
        blushLeds[i].g = temp;
      }
    }
    if(earPresent && !blushPresent && FdisplayEar) { //RMT4 2 controllers fix
      for(int i = 0; i < earLedsNum; i++) {
        c2Leds[i] = earLeds[i];
      }
      ledController[1]->showLeds(cfg.bEar);
      FdisplayEar = false;
    } else if (blushPresent && !earPresent && FdisplayBlush) {
      for(int i = 0; i < blushLedsNum; i++) {
        c2Leds[i] = blushLeds[i];
      }
      ledController[1]->showLeds(cfg.bEar);
      FdisplayBlush = false;
    } else if (blushPresent && earPresent && (FdisplayBlush || FdisplayEar)) { //ear-blush-ear
      for(int i = 0; i < (earLedsNum/2); i++) {
        c2Leds[i] = earLeds[i];
      }
      for(int i = (earLedsNum/2); i < (earLedsNum/2)+blushLedsNum; i++) {
        c2Leds[i] = blushLeds[i-(earLedsNum/2)];
      }
      for(int i = (earLedsNum/2)+blushLedsNum; i < earLedsNum+blushLedsNum; i++) {
        c2Leds[i] = earLeds[i-blushLedsNum];
      }
      ledController[1]->showLeds(cfg.bEar);
      FdisplayEar = false;
      FdisplayBlush = false;
    }
    /*if(FdisplayEar && earPresent) {
      ledController[1]->showLeds(cfg.bEar); //ears
      FdisplayEar = false;
    }
    if(FdisplayBlush && blushPresent) {
      ledController[2]->showLeds(cfg.bBlush); //blush
      FdisplayBlush = false;
    }*/
  }

  //press boot button for 10sec to reset
  if(check0button+10000 < millis() && check0button+10500 > millis() && digitalRead(0) == LOW) {
    logPrint(F("[I] Resetting to defaults"));
    cfg.setDefault();
    delay(20);
    ESP.restart();
  } else if (digitalRead(0) == HIGH && check0button+10000 > millis() && check0button < millis()) {
    check0button = 0;
  } else if (digitalRead(0) == LOW && check0button+10000 < millis() && check0button < millis()) {
    check0button = millis();
  }

  if(boopCountDirty && millis() - boopShownAt > 20000 && millis() - boopCountSaved > 20000) {
    boopCountDirty = false;                 //flash lasts longer if the total is saved once things settle
    boopCountSaved = millis();
    cfg.save();
  }

  if(sleepRequest != 0) { //from /sleep
    setSleeping(sleepRequest > 0);
    sleepRequest = 0;
  }

  if(wakeFlickReq) { //from /wakeflick: the Play button in Settings
    wakeFlickReq = false;
    wakeFlickBegin();
  }

  //Requests from the BLE task, which must not touch the panels or the filesystem itself
  if(bleDisplayReq != 0) {
    displayOn = (bleDisplayReq > 0);
    bleDisplayReq = 0;
    displayDirty = true;
  }
  if(blePhraseReq >= 0) {
    int slot = blePhraseReq;
    blePhraseReq = -1;
    showPhrase(slot);
  }
  //A press from the remote. Going through doButtonAction() means the remote inherits everything
  //the mask's own button can do - including that a game in progress swallows the press as a jump.
  if(rmtBtnReq >= 0) {
    int b = rmtBtnReq;
    uint8_t ev = rmtEvtReq;
    rmtBtnReq = -1;
    if(b >= 0 && b < 3 && phoneWantsButton()) {
      phoneButton(ev == RMT_EV_HOLD);    //any remote button answers, replies or sends too
    } else if(b >= 0 && b < 3) {
      if(ev == RMT_EV_HOLD)        doButtonAction(cfg.rmtHAct[b], cfg.rmtHFace[b], cfg.rmtHPhrase[b]);
      else if(ev == RMT_EV_DOUBLE) doButtonAction(cfg.rmtDAct[b], cfg.rmtDFace[b], cfg.rmtDPhrase[b]);
      else                         doButtonAction(cfg.rmtAct[b], cfg.rmtFace[b], cfg.rmtPhrase[b]);
    }
  }
  //The remote stays awake a few seconds after a press, so this lands while it can still hear it.
  //Sent from here rather than the receive callback because it reads the config, and it is only
  //ever one small packet per press.
  if(rmtInfoReq) {
    rmtInfoReq = false;
    rmtSendInfo();
  }
  if(rmtPairedReq) {
    rmtPairedReq = false;
    cfg.save();
    logPrint("[I] Remote paired: " + cfg.rmtMac);
  }
  if(bootReplayReq) {
    bootReplayReq = false;
    showBootBar();
  }
  if(bleScreenReq != 0) {
    bleScreenReq = 0;
    screenManualPage++;
    screenCycleAt = millis();
    screenPrevValid = false;
  }
  if(bleSaveReq) {
    bleSaveReq = false;
    cfg.save();
  }

  String queuedAnim, queuedPost;
  xSemaphoreTake(animQueueMutex, portMAX_DELAY);
  queuedAnim = animToLoad; animToLoad = "";
  queuedPost = postAnimToLoad; postAnimToLoad = "";
  xSemaphoreGive(animQueueMutex);
  if((queuedAnim != "" || queuedPost != "") && wakeFlickPhase != 0) wakeFlickEnd(); //a face change cuts the warm-up short
  //The startup bar has reached its end and handed over to the face. Arm the warm-up now, so it
  //fires on the face's first drawn frame. Done here rather than in either branch below, because
  //with transitions on the queued face is swallowed by the dip and never reaches the plain load.
  if(bootBarHandover && queuedAnim != "") {
    bootBarHandover = false;
    bootFlickPending = true;
  }
  if(cfg.transEna && visorType == "MAX72XX" && transPhase == 0 && (queuedAnim != "" || queuedPost != "")) {
    transAnim = queuedAnim; transPost = queuedPost; //hold the swap until the panels are dark
    uint8_t levels = visorBright() > 0 ? visorBright() : 1; //the dip time is shared out over the brightness steps there are
    transStepMs = cfg.transMs / levels;
    if(transStepMs < 1) transStepMs = 1;
    transPhase = 1; transLevel = visorBright(); transLastStep = millis();
    queuedAnim = ""; queuedPost = "";
  }
  if(queuedAnim != "") {
    if(sleeping) { sleeping = false; wakeAnim = ""; stillSince = millis(); } //picking a face wakes it, and stays on that face
    loadAnim(queuedAnim,"");
    wasTilt = false;
    booping = false;
  }
  if(queuedPost != "") {
    loadAnim("POSTAnimLoad",queuedPost);
  }
}
