# Case

Printing and assembly, with renders, are in the build guide at [docs/02-print-the-case.md](../docs/02-print-the-case.md).

A remix of "Working Macintosh Mini" by whosdadog (https://www.thingiverse.com/thing:7404989), licensed CC BY-NC-SA 4.0. Non-commercial use only. Credit whosdadog and share changes under the same license.

The original STL files are not copied here. Download them from the Thingiverse page if you want to rebuild with the scripts.

- `stl/` has the ready-to-print files.
- `previews/` has section and orientation renders.
- `scripts/` has the Python (trimesh) build, check and render scripts, under MIT.
- `BUILD_NOTES.txt` has the design notes from the build.

The scripts expect the original STL files in a `src/` folder (`Mac_Mini.stl`, `Front_Plate_LED.stl`, `Front_Plate_Plain_assembled.stl`) plus the Waveshare board model as `board_1_69.stl`. Run `python build.py 1.45 --ugreen --buttons` from the folder that holds `src/`.
