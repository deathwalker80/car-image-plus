# Car Image Plus

Changes the picture of **your car** that the head unit shows (MINI "La mia MINI" tile, BMW "My vehicle") on
**NBT EVO (ID6)** head units, with a PNG of your own, and puts the factory pictures back when you want.

Two ways to do it, with the very same engine on the head unit (`carimage-tool`):

| | How | Needs |
|---|---|---|
| **Car-Image-Plus.exe** (Windows) | over the ENET cable and SSH, no USB stick | SSH open on the head unit |
| **Car Image Plus** in MINI Connected / ConnectedDrive | on the head unit itself, the PNG from a USB stick | the plugin installed once with the [nbt-evo-apps](https://github.com/deathwalker80/nbt-evo-apps) stick |

**Status: 0.1.1, not tested in a car yet.** The engine, the plugin and the Windows program are tested on a PC
(the engine against a copy of the F60 picture tree, the Windows program against a simulated head unit over SSH).
Earlier builds ran in an NBT EVO emulator: changing the pictures, putting the factory ones back and the pages of the app
worked there, up to the shutdown asked by the restart command: the emulator cannot start the unit again by itself. This
build has not run in the emulator or on a head unit yet. Known problem: in the emulator (0.1.0) the screen went black
once out of two when the preview of another car was opened from "Pictures in the head unit"; the cause is not known.

## Which pictures

The series of the car is read from the `Model=` line of `/var/opt/conn/carplay/carplay.ini` (e.g.
`Model=F60-NBTEvo-0716`), the file the head unit writes from its coding. Every PNG of the HMI
(`/opt/hmi/ID5/data/ro/<brand>/<style>/assetDB`) with `hero` in its path and the series in its name is changed. On a
MINI F60 these are the big and the small picture of the tile (`Hero_ID6_F60`, 512 x 256, plus the plug-in hybrid
copies) and the iDrive 5 style picture (`hauptmenu_preview_mein_mini_car_f60.png`, 376 x 376).

A BMW with no picture of its own (M2 F87, M3 F80, M4 F82, 5 Series F10 and others) shows the one of another car: the
iDrive chooses it from its list (`<brand>/id6l/assetDB/resources.ptr`). Car Image Plus reads the same list and changes
the picture the list gives for that car. Read from the list of an F60; no BMW has tried it yet.

## The PNG

- A picture of the car **with a transparent background** (cut out). An opaque picture is refused.
- Any size up to 4096 px a side. Every picture is made for the size and the place of the car of its own factory
  picture: a PNG whose car stands where the factory car stands (e.g. 512 x 256 made on the factory picture) is kept as
  it is, every other one is fitted to the place of the factory car.
- **Pictures in the head unit:** instead of a PNG of yours, the factory picture of another car of the same brand that the
  head unit already has (a MINI F60 can show an F56). They are read from the head unit: none is in this repository.
- **One PNG for all:** the big picture and the small one are made from the same PNG. This is what the iDrive app does.
- **Two PNG** (Windows program only): one for the big pictures, one for the small ones.

## Windows program

`Car-Image-Plus.exe`, one file, nothing to install (Windows 10/11 x64).

1. Plug in the ENET cable. SSH must be open on the head unit (e.g. with
   [NBT Companion](https://github.com/deathwalker80/nbt-companion)).
2. **Connect**: the address and the default `root` password of the ID5/ID6 units are filled in (the password is never
   saved and never reaches the log). The app sends `carimage-tool` to the head unit, reads the car and shows the
   pictures it has now. A copy of the pictures in the car is kept on the PC.
3. Choose **one PNG** or **two PNG**, then **Choose the PNG...** or **Choose from the head unit...**: the head unit prepares the new pictures (again
   with **Prepare**) and the app shows them next to the ones in the car. Nothing is installed yet.
4. **Install**, then **Restart the head unit** to see them. An SSH opened with a temporary tool (e.g. Bavarian SSH) can
   close at the restart: open it again before **Connect**.
5. **Put the factory ones back** whenever you want.

Every operation goes into a complete log (`%LOCALAPPDATA%\Car-Image-Plus\logs`). Italian and English.

## iDrive app (MINI Connected / ConnectedDrive)

Install the `CarImagePlus` package with the nbt-evo-apps stick: put the folder `CarImagePlus` of the release zip in
`nbt-evo-apps/pacchetti/` of the stick, then in the omap shell `pkg.sh brand mini` (or `bmw`) and
`pkg.sh install CarImagePlus`, and reboot. Put your PNG files in a folder `car-image` at the root of a USB stick.

1. **MINI Connected > Car Image Plus**: the state of the pictures of the car and the PNG files of the stick, each with
   its thumbnail.
2. Choose a PNG: the preview shows the new big and small picture as they will be, and what was done to them.
3. **Install this picture**, then **Restart iDrive** (press it twice within 10 s) to see it.
4. **Pictures in the head unit**: the factory pictures of the other cars of the brand, 7 at a time.
5. **Put the factory ones back**: the last row of the menu; it has its own **Restart iDrive** row too.

## Safety

- The factory pictures are copied to `/var/opt/carimageplus/factory/` before the first change, and every restore takes
  them from there.
- A picture of the HMI is never written in place: the new file is written next to it, flushed, read back and checked,
  then renamed over the old one, so a power cut leaves the old picture or the new one, never half a file.
- `/fs/sda0` stays read only: it is made writable only for the writes (`/bin/mount -uw`) and read only again right
  after (`/bin/mount -ur`).
- **Probation:** after a change, if the HMI starts 3 times in a row without running for a minute, the factory pictures
  go back by themselves. The HMI keeps its pictures in memory: after that restore the new picture can still show
  until the next reboot.
- The plugin stops by itself after 3 starts that do not reach 30 s, and stays off while
  `/opt/aa/carimageplus.disable` exists.
- **Restart:** the head unit's own command, `OnOffDSICommander appreset`, the one MTools, iDriveDeck and nbt-evo-toolkit
  use to show a new picture: the head unit closes its file systems in order and starts again, and the iDrive reads its
  pictures (in the emulator the shutdown was seen; the start needs the real unit). It is
  refused while the pictures are being changed, while a software update runs and, from the iDrive, while the car moves.
  A restart asked on purpose does not count as a short start for the probation.

## Repository

| Folder | |
|---|---|
| `core/carimg.h` | the picture engine: PNG decode/encode (zlib inside), fit, checks. Freestanding C, no libraries |
| `tool/` | `carimage-tool` for hu-omap (QNX 6.5 ARM), built with clang + ld.lld (`sh tool/build.sh`) |
| `plugin/` | the HMI plugin (`car_image_plus.cpp`), the package builder (`make.py`), the icons (`icone/`) and the PC test of the plugin (`test/`) |
| `win/` | the Windows program (.NET 8 WinForms, single file) and the end-to-end test of its core against a simulated head unit (`test/`) |
| `tests/` | PC tests of the engine and of `carimage-tool` |

Building the plugin needs the HMI libraries copied from your own head unit (`plugin/link/`, not in this repository).

## Thanks

- [MTools](https://github.com/CalgonDD/Custom-ID6-Apps) by CalgonDD: the `carplay.ini` source of the series and the idea
  of the probation.
- [nbt-evo-toolkit](https://github.com/vandelayautollc/nbt-evo-toolkit) and
  [iDriveDeck](https://github.com/inotbarnacle/iDriveDeck): how `appreset` behaves on these units.
- [NBT-AAD](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto) by Sq00ky / nanaisu: the default SSH password of
  the ID5/ID6 units and much of what is known about these head units.

## License

[PolyForm Noncommercial 1.0.0](LICENSE.md). BMW, MINI and iDrive are trademarks of BMW AG; this project is not
affiliated with BMW.
