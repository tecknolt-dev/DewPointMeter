# Dew Point Meter

Shows the dew point in °C (signed, one decimal place) on a Waveshare ESP32-C6-LCD-1.3 using a Seeed Grove AHT20 temperature/humidity sensor.

![Wiring](wiring.png)

## Hardware
- Waveshare ESP32-C6-LCD-1.3 (ESP32-C6, 240×240 ST7789V2)
- Seeed Grove AHT20 (101990644), I2C address 0x38

| Grove wire | Board pin |
|---|---|
| Black (GND) | GND |
| Red (VCC) | 3V3 |
| White (SDA) | GPIO2 |
| Yellow (SCL) | GPIO3 |

## Build
- Arduino IDE, board package *esp32 by Espressif Systems* 3.x, board **ESP32C6 Dev Module**, USB CDC On Boot enabled
- Library: *GFX Library for Arduino* (Arduino_GFX)
- The AHT20 is read directly over `Wire`; no sensor library is needed

## Notes
- Dew point uses the Magnus formula with Sonntag (1990) constants (a = 17.62, b = 243.12), over water
- Samples every 2 s, rolling average of 4
- Raw T / RH / Td are printed on USB serial at 115200

73 de VK5KK
