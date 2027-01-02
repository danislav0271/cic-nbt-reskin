# NBT look for the BMW CIC

The menus of a BMW CIC (iDrive 3, 1280x480) with the look and the movements of the NBT (iDrive 4): main menu, submenus, options, split screen, the buttons on
the map, sport displays. It is a plugin inside the CIC's own HMI. Nothing of the stock software is overwritten: positions, sizes and times stay the CIC's own, and
the stock look can be switched on again in the settings.

![Main menu, settings, options and back](docs/images/movements.webp)

When a page stands, the controller grows, the bar comes, and a bright head draws the line from the controller around the bar, one after the other as in the NBT: in every menu, for the large
rows and the small buttons. The options come with a header and a clock of their own.

| | |
|---|---|
| ![Main menu](docs/images/main-menu.png) | ![Radio](docs/images/radio.png) |
| ![Options](docs/images/options.png) | ![Language and units](docs/images/language.png) |
| ![Sport displays](docs/images/sport-displays.png) | |

The pictures are from the lab: the car's own HmiMain with the plugin, in the emulator, in English, with example entries and values.

> **At your own risk.** This is a private project and has nothing to do with BMW. Try it parked, never while driving, and keep the uninstall stick at hand.

## Which CIC

A CIC HIGH with one of these builds of `HmiMain`. The installer recognises the build and installs the file made for it. In any other build the plugin finds that it
does not fit, changes nothing, and the stock menu stays.

| HmiMain | Tried |
|---|---|
| B1107-501-1123S | in the car (F30) |
| B1107-501-1123Q | in the emulator only |
| B1107-501-1123I | in the emulator only |
| B1107-501-1123B | in the emulator only |

Another build needs a dump of a car that has it: `.claude/skills/add-hmi-version/SKILL.md` describes the way step by step, for people as well as for Claude Code.

## What is here

| Folder | |
|---|---|
| `plugin/nbt` | the plugin: `NBT.so` (small, in the flash, loads the other one), `core.so` (the look, on the disk); `nbt_cic.h` has all addresses of HmiMain, `hmi/` those of the other builds |
| `installer` | the script the CIC runs from a USB stick, and its helper program |
| `tools` | `nbt_skinpack.py` makes the picture pack, `nbt_usb.py` the sticks, `cic_port.py` another build of HmiMain, `sh4vm/` the lab: the real HmiMain in an SH-4 emulator |
| `docs/CIC_HMI.md` | what was found out about HmiMain: how it paints, its windows, lists and events |
| `toolchain` | a Docker image that compiles for the CIC; the QNX 6.3 SDK does it, too |

The pictures, the font and the other files the build needs lie in `nbt_src` and `dumps`; [RESOURCES.md](RESOURCES.md) lists them.

## Build

Python 3.12 with Pillow, and an SH-4 compiler for QNX 6.3 (`ntosh-gcc`, `-m4 -ml`): the SDK, or the image of [toolchain](toolchain/README.md).

1. The files of [RESOURCES.md](RESOURCES.md) are in their places already; `sha256sum -c --quiet RESOURCES.sha256` checks them.
2. The programs, into `build/skin/sh4`. With the image, from PowerShell:

   ```powershell
   .\toolchain\build.ps1 image
   docker run --rm -v "${PWD}:/work:ro" -v "${PWD}/build/skin/sh4:/out" cic-sh4 sh /work/plugin/nbt/build.sh
   ```

   With another compiler do what `plugin/nbt/build.sh` does.
3. The picture pack: `python tools/nbt_skinpack.py nbt_src/pack/nbtskin.pak`
4. The sticks: `python tools/nbt_usb.py` makes `dist/nbt_usb_install.zip` and `dist/nbt_usb_uninstall.zip`.

## Install

The [release](https://github.com/danislav0271/cic-nbt-reskin/releases) has the finished packages; `tools/nbt_usb.py` makes the same ones in `dist`.

Unzip the package to the root of an empty FAT32 stick, start the CIC, wait until it is up, and put the stick in. It restarts by itself; `NBTINSTALL.TXT` on
the stick says what was done. `README.TXT` on the stick has the rest: switching off, the logs, uninstalling.

## Tests

- `tools/test_nbt_usb.sh` (in the image): the installer in a fake CIC.
- `tools/test_nbt_cic.py`: the addresses in `nbt_cic.h` against the dump of HmiMain.
- `tools/sh4vm/test_*.py` (in the image): the plugin in the real HmiMain. They need the dump of a whole CIC in `dumps/`, see the skill above.

## Licence

The code and the texts of this repository are under the [MIT licence](LICENSE).

**Not covered:** the pictures, the meshes, the typeface and the other files in `nbt_src/` and `dumps/`, the picture pack in the packages of the release, and the
pictures in `docs/images/`. They are the ones of BMW's CIC and NBT head units or made from them, and belong to their owners. This project has nothing to do with
BMW AG; BMW and iDrive are its trademarks.

## Donations

If you like it and want to give something back, entirely voluntary: <https://buymeacoffee.com/danislav7004>
