#!/bin/bash
# Host test of installer/copie_scr.plain.sh + nbttool.c in a fake CIC file tree, as uid 1000 (after cic-m-info's test).
#   docker run --rm -v REPO:/work:ro cic-sh4 bash /work/tools/test_nbt_usb.sh
cd /work; W=/tmp/w; rm -rf $W; mkdir -p $W/bin; chmod 777 $W
gcc -std=gnu99 -O1 -Wall -Wextra installer/nbttool.c -o $W/tool || exit 1
cat > $W/bin/mount <<'M'
#!/bin/sh
echo "mount $*" >> $NBT_TEST_ROOT/mount.log
[ -n "$FAIL_RW" ] && [ "$1" = -uw -o "$2" = -w ] && exit 1
for a; do D=$a; done
case "$1 $2" in "-uw "*|"-u -w") chmod -R u+w $D;; "-ur "*|"-u -r") chmod -R a-w $D/Hmi;; esac
M
printf '#!/bin/sh\necho AKTIV\n' > $W/bin/codingtool; cat > $W/bin/mv <<'M'
#!/bin/sh
/bin/mv "$@" || exit 1
[ ! -f /tmp/w/cut ] || kill -9 $PPID
M
chmod 755 $W/bin/*
R=$W/root; U=$R/fs/usb0; P=$U/NBTSKIN; REP=$U/NBTINSTALL.TXT; H=$R/mnt/hbdebug/nbt
PL=$R/mnt/EFS_RO/Hmi/data/ro/Plugins; F=$PL/NBT; A=$R/mnt/hbuser/HU1/ro/Plugins; bad=0
t() { if eval "$1"; then echo "ok   $SH $2"; else echo "FAIL $SH $2"; bad=$((bad+1)); fi; }
has() { grep -q "$1" $REP; }
car() { chmod -R u+w $R 2>/dev/null; rm -rf $R; mkdir -p $R/tmp $R/mnt/hbdebug $PL/MIN $A/MIN $P; echo m > $PL/MIN/MInfo.so; echo m > $A/MIN/MInfo.xml
 for f in NBT.so NBT.xml NBT.manifest core.so skin.pak version; do echo "$f 1" > $P/$f; done; cp $W/tool $P/nbttool; cp installer/copie_scr.plain.sh $U/copie_scr.sh
 chown -R 1000:1000 $R; chmod -R a-w $R/mnt/EFS_RO/Hmi; }
run() { rm -f $W/reboot $R/mount.log; chown -R 1000:1000 $R; setpriv --reuid=1000 --regid=1000 --clear-groups env NBT_TEST_ROOT=$R NBT_TEST_PROC=$W/proc NBT_TEST_BIN=$W/bin NBT_TEST_REBOOT=$W/reboot NBT_TEST_FREE_KB=$FREE FAIL_RW=$1 $SH $U/copie_scr.sh; }
for SH in dash bash; do
 car; run
 t 'has "RESULT OK" && has FLASH_INSTALLED && cmp -s $P/core.so $H/core.so && cmp -s $P/skin.pak $H/skin.pak && cmp -s $P/NBT.so $F/NBT.so && cmp -s $P/NBT.manifest $A/NBT/NBT.manifest && [ -f $W/reboot ]' "fresh install, restart"
 t 'tail -1 $R/mount.log | grep -q -- -ur && ! ls $F/*.new $H/*.new 2>/dev/null' "flash read-only again, nothing half done left"
 echo 1 > $H/guard_load; run; t 'has FLASH_SAME && has DONE_NO_REBOOT && [ ! -f $W/reboot ] && [ ! -f $R/mount.log ] && [ -f $H/guard_load ]' "again: no write, no restart"
 t '[ ! -f $H/pending ]' "nothing owed"
 echo 1 > $H/off; : > $P/retry; run; t '[ -f $W/reboot ] && [ ! -f $H/guard_load ] && [ ! -f $P/retry ] && [ ! -f $H/off ]' "retry: once, and on"
 run; t '[ ! -f $W/reboot ]' "after retry: no restart"
 echo "core 2" > $P/core.so; echo 2 > $H/guard_paint; run; t '[ -f $W/reboot ] && [ ! -f $H/guard_paint ] && [ ! -f $R/mount.log ]' "new core.so: disk only, restart, guards reset"
 echo "so 2" > $P/NBT.so; run; t 'has "BACKUP 1" && grep -q "NBT.so 1" $U/NBTBACKUP/1/NBT.so && cmp -s $P/NBT.so $F/NBT.so' "flash update with backup"
 echo "so 2b" > $P/NBT.so; : > $W/cut; run 2>/dev/null; rm $W/cut; t '[ ! -f $W/reboot ] && [ -f $H/pending ] && ! has RESULT' "cut off while the flash is written"
 run; run_ok='has UNFINISHED && has "RESULT OK" && [ -f $W/reboot ] && [ ! -f $H/pending ] && cmp -s $P/NBT.so $F/NBT.so && cmp -s $P/NBT.xml $A/NBT/NBT.xml && tail -1 $R/mount.log | grep -q -- -ur'; t "$run_ok" "the next run finishes it and restarts"
 run; t '[ ! -f $W/reboot ] && has DONE_NO_REBOOT' "and only once"
 echo "so 2" > $P/NBT.so; run
 echo "so 3" > $P/NBT.so; run 1; t 'has "RESULT ERROR" && grep -q "so 2" $F/NBT.so && [ ! -f $W/reboot ]' "flash not writable: unchanged, no restart"
 FREE=40; run; FREE=; t 'has "EFS_FULL 40" && grep -q "so 2" $F/NBT.so && [ ! -f $W/reboot ]' "flash full"
 echo log > $H/nbt.log; : > $P/logs_only; echo 9 > $P/core.so; run; rm $P/logs_only; t 'has LOGS_ONLY && [ -f $U/NBTLOGS/nbt.log ] && ! cmp -s $P/core.so $H/core.so' "logs only"
 : > $P/off; run; t '[ -f $H/off ]' "off"; rm $P/off; : > $P/on; run; t '[ ! -f $H/off ]' "on"
 : > $P/uninstall; run 1; t 'has "ERROR FLASH_REMOVE" && [ ! -d $H ] && [ -f $W/reboot ]' "uninstall, flash not writable: core.so is gone, one restart"
 run 1; t '[ ! -f $W/reboot ]' "and no second restart"
 run; t 'has FLASH_REMOVED && [ ! -d $F ] && [ ! -d $A/NBT ] && [ -f $PL/MIN/MInfo.so ] && [ -f $A/MIN/MInfo.xml ] && [ -f $W/reboot ]' "uninstall: all gone, M Info untouched"
 run; t 'has "RESULT OK" && [ ! -f $W/reboot ]' "uninstall again: nothing"
 cfw() { car; chmod -R u+w $PL; mkdir -p $PL/CFW $PL/R00 $A/CFW $C/apps/nbtmenu $C/apps/minfo $C/data/minfo; for f in $PL/CFW/CFW.so $PL/CFW/CFW.manifest $PL/R00/R00.so $A/CFW/CFW.xml $C/runtime.so $C/apps/nbtmenu/active $C/data/minfo/theme.cfg; do echo c > $f; done; chmod -R a-w $PL; }
 C=$R/mnt/hbdebug/cicfw; cfw; run
 t 'has OLD_NBT_MENU && has "RESULT ERROR" && [ ! -d $H ] && [ ! -d $F ] && [ ! -f $W/reboot ]' "old CFW test app: refused, nothing written"
 : > $P/remove_cfw; run 1; t 'has "ERROR CFW_REMOVE" && [ -f $PL/CFW/CFW.so ] && [ ! -f $W/reboot ]' "remove_cfw, flash not writable: no restart"
 mkdir $C/apps/aap; run; t 'has "OTHER_APPS aap" && [ -f $PL/CFW/CFW.so ] && [ ! -f $W/reboot ]' "remove_cfw with another app in CFW: nothing changed"; rmdir $C/apps/aap
 for c in rmdir mkdir date ls; do printf '#!/bin/sh\nexit 127\n' > $W/bin/$c; chmod 755 $W/bin/$c; done
 run; t 'has CFW_REMOVED && has "RESULT OK" && [ ! -d $PL/CFW ] && [ ! -d $PL/R00 ] && [ ! -d $A/CFW ] && [ ! -d $C/apps/nbtmenu ] && [ -f $C/data/minfo/theme.cfg ] && [ -f $U/CFWBACKUP/CFW/CFW.so ] && [ -f $PL/MIN/MInfo.so ] && [ -f $W/reboot ]' "remove_cfw without rmdir, mkdir, date, ls: CFW gone, backed up, M Info stays"
 run; t 'has CFW_NONE && [ ! -f $W/reboot ]' "remove_cfw again: no restart"
 rm $P/remove_cfw; run; t 'has FLASH_INSTALLED && has "RESULT OK" && [ -f $W/reboot ]' "then the install stick works, without these commands too"
 rm $W/bin/rmdir $W/bin/mkdir $W/bin/date $W/bin/ls
 cfw; rm $C/apps/nbtmenu/active; run; t 'has CFW_PRESENT && has FLASH_INSTALLED && has "RESULT OK" && [ -f $PL/CFW/CFW.so ] && [ -f $C/runtime.so ] && [ -f $W/reboot ]' "app deleted in CFW, CFW stays: installs, CFW untouched"
 cfw; chmod -R u+w $PL; rm $PL/CFW/*; chmod -R a-w $PL; run; t 'has FLASH_INSTALLED' "an empty CFW folder is no obstacle"
done
python3 -I tools/cic_script.py encode installer/copie_scr.plain.sh $W/s >/dev/null; python3 -I tools/cic_script.py decode $W/s $W/p >/dev/null; SH=
t 'cmp -s installer/copie_scr.plain.sh $W/p && [ $(wc -c < $W/s) -lt 9000 ]' "scrambled script"
# the finished packages, as they come onto the stick; only nbttool is the PC's
if [ -f dist/nbt_usb_install.zip ]; then
 SH=dash
 stick() { rm -rf $U; mkdir -p $U; python3 -I -m zipfile -e dist/nbt_usb_$1.zip $U; cp $W/tool $P/nbttool; mv $U/copie_scr.sh $W/s; python3 -I tools/cic_script.py decode $W/s $U/copie_scr.sh >/dev/null; }
 car; stick install; run
 t 'has "RESULT OK" && cmp -s $U/NBTSKIN/skin.pak $H/skin.pak && cmp -s build/skin/sh4/core.so $H/core.so && cmp -s build/skin/sh4/NBT.so $F/NBT.so && cmp -s plugin/nbt/NBT.xml $F/NBT.xml && [ -f $W/reboot ]' "install package"
 echo x > $H/nbt.log; echo 'core.so runs' > $R/tmp/nbt_hmi.txt; run
 t 'has "RESULT OK" && [ ! -f $W/reboot ] && [ ! -f $R/mount.log ] && cmp -s $H/nbt.log $U/NBTLOGS/nbt.log && has "HMI core.so runs"' "install package again: copies the logs, changes nothing"
 t 'has "WARN HMIMAIN_UNKNOWN"' "HmiMain not recognised: the file of 1123S, which guards itself"
 for f in dumps/hmi/B*/HmiMain dumps/stick_v14/ifs2_raw/usr/Hmi/bin/HmiMain; do
  [ -f $f ] || continue; V=$(basename $(dirname $f)); [ $V = bin ] && V=B1107-501-1123S; rm -rf $W/proc; mkdir -p $W/proc/1 $W/proc/77; echo no > $W/proc/1/as; head -c 5000 $f > $W/proc/77/as; chmod -R a+rX $W/proc
  C=$P/core_$V.so; [ -f $C ] || C=$P/core.so; car; stick install; run
  if [ -f plugin/nbt/hmi/$V.h ] || [ $V = B1107-501-1123S ]; then t 'has "HMIMAIN $V" && has "RESULT OK" && cmp -s $C $H/core.so' "HmiMain $V gets its own core.so"; else t 'has "WARN HMIMAIN_UNKNOWN" && cmp -s $P/core.so $H/core.so' "HmiMain $V is not supported"; fi
 done; rm -rf $W/proc; car; stick install; run
 echo x > $H/hung; echo 1 > $H/off; echo 1 > $U/NBTLOGS/guard_load; cp $P/core.so $W/k; echo 9 >> $P/core.so; run; cp $W/k $P/core.so
 t 'has "RESULT OK" && [ ! -f $H/hung ] && [ ! -f $H/off ] && [ ! -f $U/NBTLOGS/guard_load ]' "update after a hang: the look is on again; no old files among the logs"
 run
 K=$R/mnt/hbdebug/core; N=$U/NBTCRASH; mkdir -p $K; echo dump > $K/HmiMain.core; echo txt > $K/PidinRESET.log; echo old > $H/nbt.log.bad; printf '#!/bin/sh\necho pidin\n' > $W/bin/pidin; cp $W/bin/pidin $W/bin/sloginfo; chmod 755 $W/bin/*; rm -rf $N; run
 t 'has "CRASH report 1, 1 cores" && has "RESULT OK" && [ ! -f $W/reboot ] && cmp -s $K/HmiMain.core $N/1/HmiMain.core && [ -f $N/1/PidinRESET.log ] && [ -f $N/1/nbt.log.bad ] && [ -f $N/1/INFO.TXT ] && [ ! -f $N/1/skin.pak ]' "after a crash: its report is on the stick, the CIC as before"
 run; t 'has "CRASH nothing new" && [ ! -d $N/2 ]' "the same crash once only"
 stick uninstall; run; t 'has "RESULT OK" && [ ! -d $H ] && [ ! -d $F ] && [ -f $PL/MIN/MInfo.so ] && [ -f $W/reboot ]' "uninstall package"
 t '[ "$(cat $PL/MIN/MInfo.so)$(cat $A/MIN/MInfo.xml)" = mm ]' "M Info as before"
else echo "NOTE no packages in dist/"
fi
[ $bad = 0 ] && echo "ALL PASSED" || echo "FAILED ($bad)"; exit $bad
