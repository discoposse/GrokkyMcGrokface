# 3. Wiring and the buzzer

[Back to the guide](README.md) · Previous, [the case](02-print-the-case.md) · Next, [firmware](04-firmware.md)

Good news. The wiring step is plugging in one cable. The screen, buzzer, motion sensor and buttons all ship on the Waveshare board.

<p align="center">
  <img src="images/wiring.svg" width="900" alt="Wiring diagram. USB-C power through a short cable and the UGREEN adapter into the board. The board holds the screen, buzzer on GPIO42, motion sensor and buttons. An optional vibration module connects to P2 pin 1, 10 and 11. The Pi hub talks to the board over 2.4 GHz Wi-Fi.">
</p>

A PNG copy lives at [`images/wiring.png`](images/wiring.png) if your viewer does not show SVG.

## Power

1. Plug the UGREEN 90 degree adapter into the board's USB-C port.
2. Plug the short boot cable into the adapter. The cable leaves the case through the slot in the back.
3. Plug the other end into a USB-C charger or a computer.

Use a data cable for the first flash. After that, any USB power works, because Grokky gets its faces over Wi-Fi.

## The buzzer

The board has a small passive buzzer (B1) on GPIO42. The ESP32 cannot drive it straight from a pin, so the board switches it through a 1K resistor and an 8050 NPN transistor (Q6), with a pull-down and a flyback diode already fitted. You do nothing here.

| Pattern | Means | Sounds like |
| --- | --- | --- |
| `chirp` | a job finished | two quick blips, the second one higher |
| `double` | something needs you | two even beeps |
| `alert` | something failed | three low beeps |
| `tap` | a tiny acknowledgement | one short click |
| `long` | attention, please | one long tone |
| `hello` | a greeting | three rising notes |

Try them all from the `host` folder once the firmware is on.

```bash
./grokface buzz test          # plays every pattern with a label on screen
./grokface buzz volume 70     # 0 mutes, 100 is the loudest and the default
```

> [!IMPORTANT]
> **Firmware 0.3.4 fixed the silent buzzer.** Older firmware started at volume 60, which is a 30 percent duty cycle, and through the board's transistor that is too quiet to hear. Every command looked fine and nothing came out. 0.3.4 defaults to volume 100, which is 50 percent duty, where a passive buzzer is loudest. If your Grokky has never made a sound, flash 0.3.4 or newer. A volume you saved with `buzz volume` still wins.

## Optional vibration motor

A GPIO cannot power a motor. Use a module with its own driver and three wires.

| Board, P2 header | Module |
| --- | --- |
| pin 1, GPIO18 | SIG |
| pin 10, 3V3 | VCC |
| pin 11, GND | GND |

Then build the firmware with `-D PIN_HAPTIC=18` (or set `PIN_HAPTIC` in `firmware/include/board_pins.h`). The motor runs along with every buzz pattern. Check pin 1 against the Waveshare pinout for your board revision before you plug anything in. Stick the motor to the inside of the case floor with foam tape. The smallest MOSFET build and the parts list for it are in [firmware notes](firmware-notes.md#adding-a-vibration-motor).

> [!NOTE]
> No photo of the motor build yet, because mine does not have one. If you build it, send me a picture.
