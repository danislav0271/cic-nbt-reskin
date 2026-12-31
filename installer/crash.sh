# What the CIC keeps after HmiMain has ended: READ-ONLY on the CIC, writes to the stick only (NBTCRASH/<n>/). Part of copie_scr.sh (USB, R, H, T are its
# own), before anything is changed. Only when something is new since the last time (NBTCRASH/last).
K=$R/mnt/hbdebug/core
ls -l $K $H/guard_* $H/hung $H/nbt.log.bad 2>/dev/null > $R/tmp/nbt_crash.txt
if $T same $R/tmp/nbt_crash.txt $USB/NBTCRASH/last; then echo "CRASH nothing new"; exit 0; fi
N=1
while [ -d $USB/NBTCRASH/$N ]; do N=$((N + 1)); done
O=$USB/NBTCRASH/$N
$T mkdirs $O || { echo "CRASH no folder"; exit 0; }
{
 cat $R/tmp/nbt_crash.txt
 ls -lR $R/mnt/hbdebug/minfo
 pidin info
 set -- $(pidin -f an | grep usr/Hmi/bin/HmiMain)
 [ -n "$1" ] && pidin -p $1 mem
} > $O/INFO.TXT 2>&1
for F in $H/* $K/*.log $K/*.ass $K/core.counter $R/mnt/hbdebug/minfo/*.log $R/mnt/hbdebug/minfo/*.step $R/mnt/hbdebug/minfo/data/*.log; do
 case $F in */core.so|*/skin.pak) continue;; */minfo/*) TO=minfo_${F##*/};; *) TO=${F##*/};; esac
 [ -f $F ] && cp $F $O/$TO
done
sloginfo > $O/SLOG.TXT 2>&1
I=0
for F in $(ls -t $K); do
 case $F in *.core) ;; *) continue;; esac
 I=$((I + 1))
 [ $I -gt 4 ] && { I=4; break; }
 cp $K/$F $O/ || echo "CRASH ERROR $F"
done
cp $R/tmp/nbt_crash.txt $USB/NBTCRASH/last
sync
echo "CRASH report $N, $I cores"
