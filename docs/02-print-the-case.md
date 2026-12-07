# 2. Print and assemble the case

[Back to the guide](README.md) · Previous, [parts](01-parts.md) · Next, [wiring and the buzzer](03-wiring-and-buzzer.md)

Grokky lives in a remix of whosdadog's [Working Macintosh Mini](https://www.thingiverse.com/thing:7404989), scaled up 1.45 times so the 1.69 inch screen fits the bezel. It gets a cradle for the UGREEN adapter, two little plungers so you can press the board's buttons from outside, and a front plate that screws on.

All the print files are in [`case/stl/`](../case/stl).

## What to print

| File | What it is |
| --- | --- |
| `Mac_Mini_grokface_s145_ugreen_buttons.stl` | The body |
| `Front_Plate_grokface_plain_s145_ugreen.stl` | The front plate. Pick the `_LED_` version instead if you want a light slot. Print one. |
| `Carrier_grokface_169_s145_ugreen.stl` | The tray the board screws to |
| `Plunger_BOOT_s145_ugreen_buttons.stl` | The BOOT button plunger |
| `Plunger_PWR_s145_ugreen_buttons.stl` | The PWR button plunger |

<p align="center">
  <img src="../case/previews/preview_print_orientation_s145_ugreen_buttons.png" width="520" alt="Both plungers in their print orientation, knob end on the bed and tip up">
  <br><sub>Plungers print knob end down, tip up. No supports needed.</sub>
</p>

## Print order

Print the small parts first so a bad fit costs you minutes, not hours.

1. **Plungers.** 0.2 mm layers, 4 walls, high infill, 5 mm brim, no supports. The bed contact is only 3 mm across, so keep the brim.
2. **Carrier.** It is small and quick. Check that your UGREEN adapter sits in the cradle. I sized the cradle from the product listing, so calipers on your adapter are a good idea.
3. **Body.** Use 4 walls, because the wall next to the plunger pockets is only 0.7 mm thick.
4. **Front plate.** Same supports the original plate needs.

Test the plungers in the printed body before you print the carrier and plate. Each one should slide freely. If one sticks, sand the stem lightly or reprint the plungers at 98 percent in X and Y.

## The front plate fix

Early versions of this case had no fastener on the front plate. It only hooked under the front of the body, so it could rock in its gaps and lift off forward. The original whosdadog plate has no screw or clip either, and scaling it by 1.45 opened every gap a little more.

Since 30 November 2026 the plate screws on. Two M2 screws go in from the front, under the chin, 14 mm left and right of center. Each passes a clearance hole in the plate and cuts its own thread in a 1.6 mm pilot hole in the body. A small pad behind each hole fills the gap, so tightening the screws pulls the plate flat instead of tilting it. The screw heads hide under the chin.

<p align="center">
  <img src="../case/previews/preview_section_plate_screws_s145_ugreen.png" width="640" alt="Section through the front plate screw, showing the clearance hole in the plate, the pad and the pilot in the body">
  <br><sub>Section through one plate screw. Clearance hole in the plate, pad behind it, pilot in the body.</sub>
</p>

<p align="center">
  <img src="../case/previews/preview_plate_screws_front_back_s145_ugreen.png" width="440" alt="Front and back views of the plate with its two screw holes">
</p>

> [!TIP]
> Printed the case before 30 November 2026? Only reprint the front plate. Fit the new plate on your old body and drill a 1.6 mm pilot about 9 mm deep through each of its two screw holes. A new body print already has the pilots.

## Assembly

The plungers go in from inside, so they go in first.

<p align="center">
  <img src="../case/previews/preview_section_plungers_s145_ugreen_buttons.png" width="640" alt="Section through both plungers sitting in their guide holes above the board's side buttons">
  <br><sub>The plungers rest on the BOOT and PWR switches by gravity.</sub>
</p>

1. Turn the body upside down on the bench.
2. Push each plunger up through its pocket from inside, stem first, until the flange seats. The flange cannot pass the hole, so the plunger stays captive.
3. Fit the UGREEN adapter to the board, screw the board to the carrier and plug in the cable. Melt the heat set insert into the carrier foot if you have not yet.
4. With the body still upside down, slide the carrier in from the front. At the stop the plunger tips clear the board edge by about a third of a millimeter. Do not force it.
5. Fix the carrier with the M2 x 6 screw through the slot in the floor, into the heat set insert.
6. Hook the lower edge of the front plate around the front of the body and press it flat.
7. Drive the two M2 x 8 screws in from the front, under the chin. Stop at snug. Self tapped plastic threads strip if you crank them and last for years if you do not.
8. Turn the Mac upright. Each plunger drops onto its switch.

<p align="center">
  <img src="../case/previews/preview_top_s145_ugreen_buttons.png" width="480" alt="Top view of the case showing the BOOT plunger in the middle and the PWR plunger on the right">
  <br><sub>From the top. BOOT in the middle stands proud, PWR on the right sits just below the surface.</sub>
</p>

## The buttons

Facing the Mac from the front

- **BOOT** is in the middle and stands 1 mm proud. Press it with a finger for a happy bounce, hold it to step through brightness levels.
- **PWR** is on the right and sits half a millimeter below the top, so you need a pen tip. On USB power it does nothing, which is exactly what you want from a button you might bump.
- **RST** is on the left and sealed inside. To reach it, take off the front plate, remove the carrier screw and slide the carrier out.

To open the case, remove the two plate screws and pull the plate forward.

The full design notes, with every clearance and the reasoning behind them, are in [`case/BUILD_NOTES.txt`](../case/BUILD_NOTES.txt).

## License

Everything in `case/stl` and `case/previews` is CC BY-NC-SA 4.0, a remix of "Working Macintosh Mini" by whosdadog. Non-commercial use only, credit required, and changes are shared under the same license. See [`case/LICENSE`](../case/LICENSE).

> [!NOTE]
> The pictures on this page are renders from the build scripts. A photo of a real assembled Grokky goes here once I take a good one.
