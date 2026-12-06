# 1. Parts list

[Back to the guide](README.md) · Next, [print the case](02-print-the-case.md)

Grokky is cheap on purpose. One board, one adapter, a cable and a few screws. The Pi hub is optional and you may already have one in a drawer.

## The face

| Part | Notes |
| --- | --- |
| Waveshare ESP32-S3-LCD-1.69, the version **without touch** | [Amazon](https://link.amazon/B06v1Vqt2) (affiliate link) or [Waveshare's own page](https://www.waveshare.com/esp32-s3-lcd-1.69.htm). Waveshare brand, no touch, ESP32-S3R8, QMI8658 motion sensor. |
| UGREEN 90 degree USB-C adapter, 3 pack | [Amazon](https://link.amazon/B0dacsdOi) (affiliate link). Turns the cable so it fits behind the tiny Mac. |
| USB-C data cable with a short plug boot | The boot must be no larger than 12 x 8 mm and 22 mm long, and the cord about 4 mm thick. Some cables only charge. You want one that moves data. |
| 2 x M2 x 8 mm screws | Hold the front plate on. M2 x 10 grips better if you have them. |
| 1 x M2 x 6 mm screw and 1 x M2 heat set insert (3 x 3.5 mm) | Hold the carrier to the floor of the case |
| A few short M2 screws | Hold the board to the carrier |
| Filament | PLA or PETG. Any color, though beige is the correct answer for a Macintosh. |

The Amazon links for the display board and the USB-C adapter above are affiliate links. As an Amazon Associate I earn from qualifying purchases, at no extra cost to you.

> [!NOTE]
> The Amazon listing does not say V2 anywhere. My board is a V2 unit (QFN56, rev 0.2). Check the revision on yours, because pins can differ between board versions. The firmware pin map is in [`firmware/include/board_pins.h`](../firmware/include/board_pins.h).

## The hub (optional, and very much recommended)

| Part | Notes |
| --- | --- |
| Raspberry Pi Zero 2 W | Runs the relay all day on about a watt. Any always-on Linux machine works too. |
| microSD card, 16 GB or more | For Raspberry Pi OS Lite |
| A 5 V USB power supply for the Pi | The official 2.5 A supply is a safe bet |
| Something to power Grokky | A spare USB-C charger, or a port on the computer it sits next to |

## Optional extras

| Part | Why |
| --- | --- |
| A vibration module with its own driver, such as the DFRobot Gravity Vibration Module (DFR0440) | Grokky has a buzzer on board. A motor adds a buzz you can feel. Wiring is in [step 3](03-wiring-and-buzzer.md#optional-vibration-motor). |
| Calipers | The UGREEN cradle was sized from the product listing. Measuring your adapter before you print saves a reprint. |

## Tools

- 3D printer
- Small Phillips screwdriver
- Soldering iron for the heat set insert (a fine tip pushes it in nicely)
- A Mac with Homebrew for flashing
