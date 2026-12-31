#!/bin/sh
# core.so, NBT.so and the USB installer's nbttool for the CIC (SH4, QNX 6.3). Inside the cic-sh4 image; the repository is at /work, output in /out.
# core.so is for HmiMain B1107-501-1123S; hmi/<build>.h (tools/cic_port.py) makes core_<build>.so for another one.
set -eu
V=$(cat /work/plugin/nbt/VERSION)
W="-Wall -Wextra -Werror -Wno-strict-prototypes -std=gnu99 -fvisibility=hidden -fno-common"
cd /work/plugin/nbt
ntosh-gcc-3.3.5 -m4 -ml -shared -O2 $W -DNBT_VERSION="\"$V\"" -Wl,-soname,core.so -Wl,-z,defs -o /out/core.so nbt_core.c nbt_chip.c nbt_kept.c nbt_menu.c nbt_panel.c nbt_tilt.c nbt_pics.c nbt_draw.c
python3 -I /opt/qnx630/toolchain/elfcheck.py --module /out/core.so
for h in hmi/*.h; do
    [ -f "$h" ] || continue
    n=$(basename "$h" .h)
    ntosh-gcc-3.3.5 -m4 -ml -shared -O2 $W -DNBT_VERSION="\"$V\"" -DCIC_PORT="\"$h\"" -Wl,-soname,core.so -Wl,-z,defs -o "/out/core_$n.so" nbt_core.c nbt_chip.c nbt_kept.c nbt_menu.c nbt_panel.c nbt_tilt.c nbt_pics.c nbt_draw.c
    python3 -I /opt/qnx630/toolchain/elfcheck.py --module "/out/core_$n.so"
done
ntosh-gcc-3.3.5 -m4 -ml -shared -Os $W -Wl,-soname,NBT.so -Wl,-z,defs -o /out/NBT.so nbt_hmi.c
python3 -I /opt/qnx630/toolchain/elfcheck.py --module /out/NBT.so
ntosh-gcc-3.3.5 -m4 -ml -Os $W -o /out/nbttool /work/installer/nbttool.c
python3 -I /opt/qnx630/toolchain/elfcheck.py /out/nbttool
ls -l /out/*.so /out/nbttool
