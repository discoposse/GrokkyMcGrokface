#pragma once
// Waveshare ESP32-S3-LCD-1.69 V2 pin map.
// Taken from an earlier working sidebar project (confirmed V2 LCD pins and a raw ST7789 init).
#define PIN_LCD_MOSI 7
#define PIN_LCD_SCLK 6
#define PIN_LCD_CS   5
#define PIN_LCD_DC   4
#define PIN_LCD_RST  8
#define PIN_LCD_BL   15
#define PIN_SYS_EN   41   // board power latch, held high
#define PIN_BUZZER   42   // onboard passive buzzer B1, driven by an 8050 NPN (Q6) through 1K. Keep it low when silent,
                          // a buzzer held on draws current all the time and heats the regulator.
// Optional vibration motor. -1 means none is fitted. The board's 12-pin P2 header has GPIO18, 17, 16, 3 and 2
// free. GPIO18 is P2 pin 1. Never wire a motor straight to a GPIO, it needs a driver (see docs/firmware-notes.md).
#ifndef PIN_HAPTIC
#define PIN_HAPTIC   -1   // or build with -D PIN_HAPTIC=18
#endif

// Panel is natively 240x280 portrait. Firmware runs landscape: 280 wide x 240 tall.
// MADCTL = BGR (0x08) | MV (0x20) | one of MX (0x40) or MY (0x80).
//   0x68 = MX|MV|BGR : USB-C at the BOTTOM of the picture, buttons at the top. This is how the board sits in the Mac case (default).
//   0xA8 = MY|MV|BGR : same picture rotated 180 degrees, USB-C at the TOP.
// To flip upside down, change LCD_ORIENTATION to the other value and reflash.
#define LCD_ORIENTATION_USB_BOTTOM_CASE 0x68
#define LCD_ORIENTATION_USB_TOP         0xA8
#define LCD_ORIENTATION LCD_ORIENTATION_USB_BOTTOM_CASE

#define LCD_W 280
#define LCD_H 240
#define LCD_X_OFFSET 20         // ST7789 RAM is 240x320. After MV swap the 280 axis is columns, window starts at col 20
#define LCD_Y_OFFSET 0
#define LCD_MADCTL   LCD_ORIENTATION
#define LCD_SPI_HZ   27000000

// Onboard QMI8658C IMU (shared I2C bus with RTC and the FPC header).
// Source: Waveshare docs (docs.waveshare.com/ESP32-S3-Touch-LCD-1.69, same board family) and
// arduino-esp32 variant pins_arduino.h: SDA=GPIO11, SCL=GPIO10, 7-bit address 0x6B, INT1=GPIO38.
#define PIN_I2C_SDA  11
#define PIN_I2C_SCL  10
#define IMU_ADDR     0x6B
#define PIN_BTN_BOOT 0          // BOOT button, active low
