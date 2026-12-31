#!/bin/ksh
# Logs of the NBT skin and what the CIC itself keeps after a crash. READ-ONLY on the CIC: writes to the stick only (NBTCRASH/<n>/).
# After the log stick of the owner's cic-m-info, whose core dumps came from the same folder. Needs the marker NBTLOGS.TXT on the stick.
trap '' HUP
R=$NBT_TEST_ROOT
PATH=${NBT_TEST_BIN:+$NBT_TEST_BIN:}/bin:/usr/bin:/sbin:/usr/sbin:/proc/boot:/mnt/EFS_RO/bin:/mnt/EFS_RO/opt/bin:/opt/bin
export PATH
USB=
for D in "$1" $R/fs/usb0 $R/fs/usb1; do
 [ -n "$D" ] && [ -f "$D/NBTLOGS.TXT" ] && { USB=$D; break; }
done
[ -n "$USB" ] || exit 0
echo "started, arg1=$1" >> $USB/NBTSTART.TXT      # first of all: did the CIC run it?
sync
N=1
while [ -d $USB/NBTCRASH/$N ]; do N=$((N + 1)); done
O=$USB/NBTCRASH/$N
[ -d $USB/NBTCRASH ] || mkdir $USB/NBTCRASH >> $USB/NBTSTART.TXT 2>&1
mkdir $O >> $USB/NBTSTART.TXT 2>&1
[ -d $O ] || O=$USB/NBTLOGS      # the installer has made it already
[ -d $O ] || O=$USB
exec > $O/INFO.TXT 2>&1
H=$R/mnt/hbdebug/nbt
K=$R/mnt/hbdebug/core
echo "NBT skin logs, read-only"
ls -l $H $K
# the small ones first
for F in $H/*; do
 case $F in */core.so|*/skin.pak) continue;; esac
 [ -f $F ] && cp $F $O/ && echo "COPIED $F"
done
[ -f $R/tmp/nbt_hmi.txt ] && cp $R/tmp/nbt_hmi.txt $O/ && echo "COPIED nbt_hmi.txt"
# what the CIC wrote about the graphics chip, its processes and the crash
for F in $K/*.log $K/*.ass $K/core.counter; do
 [ -f $F ] && cp $F $O/ && echo "COPIED $F"
done
for F in $R/mnt/hbdebug/minfo/*.log $R/mnt/hbdebug/minfo/*.cfg $R/mnt/hbdebug/minfo/*.step $R/mnt/hbdebug/minfo/data/*.log; do
 [ -f $F ] && cp $F $O/minfo_${F##*/} && echo "COPIED $F"
done
ls -lR $R/mnt/hbdebug/minfo
sync
echo "== memory"
pidin info
set -- $(pidin -f an | grep usr/Hmi/bin/HmiMain)
[ -n "$1" ] && pidin -p $1 mem
sync
sloginfo > $O/SLOG.TXT 2>&1
sync
# the newest first, one of each at a time: the stick may be taken out too early
I=0
for F in $(ls -t $K); do
 case $F in *.core) ;; *) continue;; esac
 I=$((I + 1))
 [ $I -gt 4 ] && break
 echo "COPYING $F"; sync
 cp $K/$F $O/ && echo "COPIED $F" || echo "ERROR $F"
 sync
done
# the skin's log once more, when its pictures should be loaded
sleep ${NBT_TEST_SLEEP:-75}
[ -f $H/nbt.log ] && cp $H/nbt.log $O/nbt_later.log && echo "COPIED nbt_later.log"
pidin info
sloginfo > $O/SLOG2.TXT 2>&1
echo "DONE"
sync
exit 0
