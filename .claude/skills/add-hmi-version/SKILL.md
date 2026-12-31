---
name: add-hmi-version
description: Use when adding support for another build of the CIC's HmiMain (another car, "table word ... is ...", "another HmiMain", HMIMAIN_UNKNOWN in NBTINSTALL.TXT, a new dump in dumps/hmi), or when an address in nbt_cic.h was added or changed and the other builds must be made again. Covers finding the addresses, the installer, the tests in the lab, and when a build must not be supported.
---

# Another build of HmiMain

The source is written for **B1107-501-1123S**. Everything that depends on the build is a number in `plugin/nbt/nbt_cic.h`; `plugin/nbt/hmi/<build>.h` replaces
the ones that are others elsewhere. `tools/cic_port.py` makes that file from the two programs. The C source has no `#if` for a build.

## Rules

1. **No number by guess.** Every one comes from the tool, or from code that was read in both programs. An address that is "alike" is open, not found.
2. **Do not weaken a check to make a build pass.** `core.so` checks the tables, the fingerprints of the functions and the words it replaces, and leaves the
   stock menu alone when one does not match. That is what protects a car.
3. Dumps of whole cars stay out of git (`dumps/hmi/` is ignored). Never write to `/dev/fs0*`. The dump only reads.
4. A build that was not run in the lab is not supported. Say "lab only" until somebody has tried it in a car, parked.

## 1. The files

Read from a car that has that build, into `dumps/hmi/<build>/` (the name of the folder is the build as it is written in HmiMain itself, e.g. `grep -ao 'B1[0-9]*-50[0-9]-[0-9]*[A-Z]' HmiMain` gives `B1107-501-1123Q`):

- `HmiMain` (`/usr/Hmi/bin/HmiMain`, in the second image file system of the flash)
- `ResDB.*`, `Frutiger.ttf`, `HmiGen_*.xml` (`/usr/Hmi/data/ro/`)
- `libgf.so.1`, `devg-carmine.so`, `libAppFramework.A.so`, `libCoreFramework.A.so` (`/lib/dll`, `/usr/lib`)

The same files of 1123S, the reference, are needed in `dumps/stick_v14/`. Without a dump of HmiMain a build cannot be added: a finished plugin or a version
number does not hold the addresses.

## 2. How near is it?

    python tools/cic_port.py compare <build>

| What it prints | Meaning |
|---|---|
| code more than 90 %, no line under the tables, offsets only single odd values, no picture changed or missing | only addresses move: go on with step 3 |
| `insert` / `delete` in a table | a virtual function more or less: every number of a virtual function and `CIC_PEER_PAINT` behind that word is another one for that class |
| the same offset moved many times (`-4 18 times`) | an object has another layout: find which class it is before changing anything |
| pictures changed or missing | the skin replaces pictures by their number: look at each one, a wrong number paints a wrong picture |
| a table is missing | that part of the skin (e.g. the sport displays) cannot be there |

The single odd values (`+36793 1 times`) are words that the comparison takes for a number and are none.

## 3. The numbers

    python tools/cic_port.py make <build>

It lays the whole code of both programs side by side (jumps and literals masked), takes a function's address from that, and an address of data from what the same
instruction loads in both. It then compares the instructions of every function with a fingerprint, and checks that the words we replace hold the functions we
expect. It writes `plugin/nbt/hmi/<build>.h` **only when nothing is open**.

For an open line read the code in both programs (`tools/sh4dis.py` if you have it, or any SH-4 disassembler) and find out why:

- *only alike*: the function was changed. Compare what it does and what it reads from its object; the hook may not be valid any more.
- *other contents*, *does not hold*: the table has another layout, see step 2.
- *N of M words differ*: the function is there but is another one. If the difference is an offset in an object, that offset is ours to change, too.

If something has to differ by more than an address, make it a named number in `nbt_cic.h` first (with the address where 1123S uses it), so that the header of
the build can replace it. The `core.so` of 1123S must stay byte for byte the same: compare its sha256 before and after.

## 4. The installer

`make` prints one line for `known()` in `installer/nbttool.c`. That is how the installer recognises the running HmiMain (the sum of its first 276 bytes) and
takes `core_<build>.so`. Nothing else has to be changed: `plugin/nbt/build.sh` and `tools/nbt_usb.py` take every header in `plugin/nbt/hmi/`.

## 5. Build and test

Build as in the README, then the lab: the real HmiMain of that build, in an SH-4 emulator.

    python tools/cic_port.py lab <build>
    # a folder <skin> with core_<build>.so as core.so, NBT.so and nbttool
    docker run --rm -v "<repo>:/work:ro" -v "<repo>/build/port/<build>/sh4vm:/work/tools/sh4vm:ro" -v "<skin>:/skin:ro" -v "<out>:/out" cic-sh4 \
        sh -c "cd /work/tools/sh4vm && python3 test_car.py"

`lab` lists the addresses it is not sure of; `0x9360000` and `0x8fd0000` are limits, not addresses, and are always there.

All of these must pass, as they do for 1123S. They do not depend on each other; run three or four at a time:

- `test_car.py`, `test_sub.py`, `test_move.py`, `test_hmi.py`
- `test_live.py 921` (a random walk; take a few other numbers, too), and `to_menu`, `map_to_menu`, `beside_map`, `plugin_waits`, `wide`, `ball`, `dials`
- `sh tools/test_nbt_usb.sh` in the image: each build gets its own file, an unknown one the file of 1123S, which refuses to run in it

**A suite has passed only when its last line says so** (`ALL PASSED (n)`, `...: ok`). No `FAIL` in the output is not enough: a run that was cut off by a time
limit has none either. The large suites take cases by name (`test_car.py enter options twice`): give them in groups of three to seven.

If the first test says the look does not run, print the plugin's `nbt.log`: it names the first word that does not match (`table word ... is ...`,
`another HmiMain: function at ...`). The number is wrong, not the check.

Then **look** at the pictures of the main menu, a submenu, options, a split screen and the map, and compare them with those of 1123S.

## 6. Say what is proven

Add the build to the table in the README as "lab" or "car", with the date. A car test is by the owner of the car, parked, with the uninstall stick ready.

When an address is added to `nbt_cic.h` later, run `make` again for every build; it refuses when it cannot find the new one.
