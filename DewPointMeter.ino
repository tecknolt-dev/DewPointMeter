/*
  Dew Point Meter  —  VK5KK
  Board : Waveshare ESP32-C6-LCD-1.3 (ESP32-C6FH4, ST7789V2 240x240 IPS)
  Sensor: Seeed Grove AHT20 (101990644), I2C addr 0x38

  Shows dew point only, in °C, signed, one decimal place (e.g. "+12.3", "-4.7").

  Arduino IDE:
    Board package : esp32 by Espressif Systems 3.x (Waveshare quote 3.0.1)
    Board         : ESP32C6 Dev Module
    USB CDC On Boot: Enabled   (for Serial over the USB-C port)
    Library       : GFX Library for Arduino (Arduino_GFX, moononournation)
                    Waveshare's demo pack uses v1.4.9
  AHT20 is driven directly over Wire — no sensor library needed.

  Wiring (Grove cable -> bottom header):
    Black  GND -> GND
    Red    VCC -> 3V3
    White  SDA -> GPIO2
    Yellow SCL -> GPIO3
*/

#include <Wire.h>
#include <Arduino_GFX_Library.h>
#include <math.h>

// ---------- LCD pins (Waveshare ESP32-C6 LCD family mapping) ----------
// Verify against the ESP32C6-1.3 schematic. If the panel stays dark,
// LCD_BL is the first suspect.
#define LCD_MOSI 6
#define LCD_SCLK 7
#define LCD_CS   14
#define LCD_DC   15
#define LCD_RST  21
#define LCD_BL   22

// ---------- I2C pins (bottom header) ----------
#define I2C_SDA  2
#define I2C_SCL  3
#define AHT20_ADDR 0x38

// ---------- Behaviour ----------
#define SAMPLE_MS   2000   // AHT20 max ~1 sample/2 s to avoid self-heating
#define AVG_N       4      // rolling average of dew point samples

// Magnus constants (Sonntag 1990, over water, -45..+60 °C)
static const float MAG_A = 17.62f;
static const float MAG_B = 243.12f;

Arduino_DataBus *bus = new Arduino_ESP32SPI(LCD_DC, LCD_CS, LCD_SCLK, LCD_MOSI, GFX_NOT_DEFINED);
// 240x240 panel on a 240x320 controller: row offset 80 applies in rotation 2
Arduino_GFX *gfx = new Arduino_ST7789(bus, LCD_RST, 0 /*rotation*/, true /*IPS*/,
                                      240, 240, 0, 0, 0, 80);

// ---------------- AHT20 ----------------
static uint8_t crc8(const uint8_t *d, uint8_t n) {
  uint8_t c = 0xFF;
  for (uint8_t i = 0; i < n; i++) {
    c ^= d[i];
    for (uint8_t b = 0; b < 8; b++) c = (c & 0x80) ? (c << 1) ^ 0x31 : (c << 1);
  }
  return c;
}

static uint8_t ahtStatus() {
  Wire.requestFrom(AHT20_ADDR, 1);
  return Wire.available() ? Wire.read() : 0xFF;
}

static bool ahtInit() {
  delay(40);                                   // power-on time
  Wire.beginTransmission(AHT20_ADDR);
  if (Wire.endTransmission() != 0) return false;
  if (!(ahtStatus() & 0x08)) {                 // not calibrated -> init
    Wire.beginTransmission(AHT20_ADDR);
    Wire.write(0xBE); Wire.write(0x08); Wire.write(0x00);
    Wire.endTransmission();
    delay(10);
  }
  return ahtStatus() & 0x08;
}

static bool ahtRead(float &tC, float &rh) {
  Wire.beginTransmission(AHT20_ADDR);
  Wire.write(0xAC); Wire.write(0x33); Wire.write(0x00);
  if (Wire.endTransmission() != 0) return false;
  delay(80);
  uint32_t t0 = millis();
  while (ahtStatus() & 0x80) {                 // busy
    if (millis() - t0 > 100) return false;
    delay(5);
  }
  uint8_t d[7];
  if (Wire.requestFrom(AHT20_ADDR, 7) != 7) return false;
  for (int i = 0; i < 7; i++) d[i] = Wire.read();
  if (crc8(d, 6) != d[6]) return false;

  uint32_t rawH = ((uint32_t)d[1] << 12) | ((uint32_t)d[2] << 4) | (d[3] >> 4);
  uint32_t rawT = ((uint32_t)(d[3] & 0x0F) << 16) | ((uint32_t)d[4] << 8) | d[5];
  rh = rawH * 100.0f / 1048576.0f;
  tC = rawT * 200.0f / 1048576.0f - 50.0f;
  return true;
}

static float dewPoint(float tC, float rh) {
  if (rh < 0.1f) rh = 0.1f;
  if (rh > 100.0f) rh = 100.0f;
  float g = logf(rh / 100.0f) + (MAG_A * tC) / (MAG_B + tC);
  return (MAG_B * g) / (MAG_A - g);
}

// ---------------- Display ----------------
static const uint16_t COL_BG    = RGB565_BLACK;
static const uint16_t COL_LABEL = RGB565_LIGHTGREY;
static const uint16_t COL_VALUE = RGB565_WHITE;
static const uint16_t COL_ERR   = RGB565_RED;

static String lastShown = "";

static void drawStatic() {
  gfx->fillScreen(COL_BG);
  gfx->setTextColor(COL_LABEL);
  gfx->setTextSize(3);                         // 18x24 px chars
  const char *lbl = "DEW POINT";
  gfx->setCursor((240 - 9 * 18) / 2, 40);
  gfx->print(lbl);
  // "°C" units line
  gfx->setTextSize(4);                         // 24x32 px chars
  int ux = (240 - 2 * 24) / 2 + 6;
  gfx->drawCircle(ux - 6, 168, 5, COL_LABEL);
  gfx->drawCircle(ux - 6, 168, 4, COL_LABEL);
  gfx->setCursor(ux + 2, 164);
  gfx->print("C");
}

static void showValue(const String &s, uint16_t col) {
  if (s == lastShown) return;                  // redraw only on change
  lastShown = s;
  gfx->fillRect(0, 90, 240, 60, COL_BG);
  gfx->setTextColor(col);
  gfx->setTextSize(s.length() <= 5 ? 7 : 6);  // size 7 = 42x56 px chars
  int cw = 6 * (s.length() <= 5 ? 7 : 6);
  gfx->setCursor((240 - (int)s.length() * cw) / 2 + 3, 94);
  gfx->print(s);
}

// ---------------- Main ----------------
float dpBuf[AVG_N];
int dpCount = 0, dpIdx = 0;
bool sensorOK = false;

void setup() {
  Serial.begin(115200);

  pinMode(LCD_BL, OUTPUT);
  digitalWrite(LCD_BL, HIGH);
  gfx->begin();
  drawStatic();
  showValue("----", COL_VALUE);

  Wire.begin(I2C_SDA, I2C_SCL, 100000);
  sensorOK = ahtInit();
  if (!sensorOK) showValue("NO SNS", COL_ERR);
}

void loop() {
  static uint32_t last = 0;
  if (millis() - last < SAMPLE_MS) return;
  last = millis();

  if (!sensorOK) { sensorOK = ahtInit(); if (!sensorOK) return; }

  float t, rh;
  if (!ahtRead(t, rh)) {
    showValue("ERR", COL_ERR);
    sensorOK = false;
    return;
  }

  float dp = dewPoint(t, rh);
  dpBuf[dpIdx] = dp;
  dpIdx = (dpIdx + 1) % AVG_N;
  if (dpCount < AVG_N) dpCount++;
  float avg = 0;
  for (int i = 0; i < dpCount; i++) avg += dpBuf[i];
  avg /= dpCount;

  float r = roundf(avg * 10.0f) / 10.0f;
  if (r == 0.0f) r = 0.0f;                     // kill "-0.0"
  char buf[12];
  snprintf(buf, sizeof(buf), "%+.1f", r);
  showValue(String(buf), COL_VALUE);

  Serial.printf("T=%.2f C  RH=%.1f %%  Td=%.2f C  shown=%s\n", t, rh, dp, buf);
}
