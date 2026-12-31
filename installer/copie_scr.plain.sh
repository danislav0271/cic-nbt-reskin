#!/bin/ksh
# USB installer of the NBT skin; the CIC runs it (scrambled, tools/cic_script.py) from a FAT32 stick. Report: NBTINSTALL.TXT.
# Markers (empty files) beside the files to install:
#   NBTSKIN/logs_only     only copy the logs to NBTLOGS/
#   NBTSKIN/uninstall     remove the skin
#   NBTSKIN/off, on       NBT look off / on (as the row in Settings), from the next start of the CIC on
#   NBTSKIN/remove_cfw    remove the CFW of the first tests (not when it has other apps)
#   NBTSKIN/retry         forget earlier crashes and "Off", and restart; once
# It writes only to Plugins/NBT (flash and hbuser) and /mnt/hbdebug/nbt (remove_cfw: CFW's own places). NBT_TEST_*: host test only.
trap '' HUP
R=$NBT_TEST_ROOT
PATH=${NBT_TEST_BIN:+$NBT_TEST_BIN:}/bin:/usr/bin:/sbin:/usr/sbin:/proc/boot:/mnt/EFS_RO/bin:/mnt/EFS_RO/opt/bin:/opt/bin
export PATH
umask 022
USB=
for D in "$1" $R/fs/usb0 $R/fs/usb1; do
 [ -n "$D" ] && [ -f "$D/NBTSKIN/version" ] && { USB=$D; break; }
done
[ -n "$USB" ] || exit 0
P=$USB/NBTSKIN
LOG=$USB/NBTINSTALL.TXT
H=$R/mnt/hbdebug/nbt
EFS=$R/mnt/EFS_RO
PL=$EFS/Hmi/data/ro/Plugins
F=$PL/NBT
C=$R/mnt/hbdebug/cicfw
T=$R/tmp/nbttool
[ -f $LOG ] && { cat $LOG; echo "----"; } >> $USB/NBTINSTALL_OLD.TXT
echo "NBT skin installer $(cat $P/version)" > $LOG || exit 0
exec >> $LOG 2>&1
date
cp $P/nbttool $T && chmod 755 $T || { echo "ERROR NO_TOOL"; sync; exit 0; }
ERR=0
REBOOT=0
flash_rw() { mount -uw $EFS || mount -u -w /dev/fs0p3 $EFS; }
flash_ro() { sync; mount -ur $EFS || mount -u -r /dev/fs0p3 $EFS; sync; }
# the manifest first: power loss must not leave it without its NBT.so
wipe() { [ -d $1 ] || return 0; rm -f $1/NBT.manifest; rm -f $1/NBT.xml $1/NBT.so $1/*.new; $T rmdir $1; }

# ---- 1. logs (always) ----
# by NBT.so, in RAM: was it loaded since the last start?
if [ -f $R/tmp/nbt_hmi.txt ]; then while read L; do echo "HMI $L"; done < $R/tmp/nbt_hmi.txt; else echo "HMI not loaded"; fi
$T mkdirs $USB/NBTLOGS
for N in nbt.log nbt.log.1 nbt.log.bad hung guard_load guard_paint guard_panel guard_panel2 off version; do
 [ -f $H/$N ] && cp $H/$N $USB/NBTLOGS/$N && echo "LOG $N" || rm -f $USB/NBTLOGS/$N
done
[ -f $P/crash.sh ] && ( . $P/crash.sh )
if [ -f $P/logs_only ]; then echo "DONE LOGS_ONLY"; sync; exit 0; fi

# ---- 2. checks ----
echo "REMOTE_HMI $(codingtool get gHMI fREMOTE_HMI 2>&1)"
echo "EFS_FREE_KB $($T free $EFS)"
HDD=$($T free $R/mnt/hbdebug)
echo "HDD_FREE_KB $HDD"
[ -f $PL/CFW/CFW.so ] && echo "CFW_PRESENT"
# core.so is made for one build of HmiMain; that of 1123S refuses to run in others
CORE=core.so
V=$($T hmi) && echo "HMIMAIN $V" || echo "WARN HMIMAIN_UNKNOWN"
[ -n "$V" ] && [ -f $P/core_$V.so ] && CORE=core_$V.so

# backup of our flash folder to NBTBACKUP/<n>/ (only if it differs from the last one)
BK=
backup() {
 [ -f $F/NBT.so ] || { echo "BACKUP_NONE"; return 0; }
 N=1
 while [ -d $USB/NBTBACKUP/$N ]; do N=$((N + 1)); done
 L=$((N - 1))
 if [ $L -gt 0 ] && $T same $F/NBT.so $USB/NBTBACKUP/$L/NBT.so && $T same $F/NBT.xml $USB/NBTBACKUP/$L/NBT.xml &&
    $T same $F/NBT.manifest $USB/NBTBACKUP/$L/NBT.manifest; then BK=$L; echo "BACKUP_SAME $L"; return 0; fi
 $T mkdirs $USB/NBTBACKUP/$N && cp $F/NBT.so $F/NBT.xml $F/NBT.manifest $USB/NBTBACKUP/$N/ &&
  BK=$N && echo "BACKUP $N" && return 0
 echo "ERROR BACKUP"; return 1
}
# a run that is cut off owes a restart
begin() { [ -f $H/pending ] || { echo 1 > $H/pending; sync; }; }
# the other HmiMain configurations read their own ro/Plugins copy of the XML and manifest
alt() {
 for A in $R/mnt/hbuser/*/ro/Plugins; do
  [ -d "$A" ] || continue
  if [ "$1" = remove ]; then wipe $A/NBT; echo "ALT_REMOVED $A"
  elif $T same $P/NBT.xml $A/NBT/NBT.xml && $T same $P/NBT.manifest $A/NBT/NBT.manifest; then echo "ALT_SAME $A"
  else begin; $T mkdirs $A/NBT && $T copy $P/NBT.xml $A/NBT/NBT.xml && $T copy $P/NBT.manifest $A/NBT/NBT.manifest &&
   echo "ALT $A" || echo "WARN ALT $A"
  fi
 done
}

if [ -f $P/uninstall ]; then
 # ---- 3a. remove: the disk first, without core.so the CIC is stock whatever happens to the flash ----
 if [ -d $H ]; then
  rm -f $H/core.so; rm -rf $H
  if [ -d $H ]; then echo "ERROR HDD_REMOVE"; ERR=1; else echo "HDD_REMOVED"; REBOOT=1; fi
 else echo "HDD_NONE"
 fi
 if [ -d $F ]; then
  backup || echo "WARN no backup: removing anyway"   # this is also the rescue stick
  flash_rw; wipe $F; flash_ro
  # only for something that is gone now: a stick left in must not restart it again and again
  if [ -d $F ]; then echo "ERROR FLASH_REMOVE"; ERR=1; else echo "FLASH_REMOVED"; REBOOT=1; fi
 else echo "FLASH_NONE"
 fi
 alt remove
elif [ -f $P/remove_cfw ]; then
 # ---- 3c. the CFW of the first tests: flash files saved to CFWBACKUP/, then removed, manifests first ----
 for A in $C/apps/*; do
  N=${A##*/}
  [ -d "$A" ] && [ "$N" != nbtmenu ] || continue
  [ "$N" = minfo ] && [ -f $PL/MIN/MInfo.so ] && continue   # M Info has its own plugin since 0.4
  echo "ERROR CFW_HAS_OTHER_APPS $N"; ERR=1
 done
 if [ $ERR = 1 ]; then echo "Nothing was changed."
 elif [ ! -f $PL/CFW/CFW.so ]; then echo "CFW_NONE"
 else
  for N in CFW R00 R01 R02 R03; do
   [ -d $PL/$N ] || continue
   $T mkdirs $USB/CFWBACKUP/$N
   for A in $PL/$N/*; do   # what an interrupted run saved stays
    B=$USB/CFWBACKUP/$N/${A##*/}
    [ -f $A ] || continue
    $T same $A $B || { rm -f $B; cp $A $B && $T same $A $B; } || { echo "ERROR BACKUP $A"; ERR=1; }
   done
  done
  if [ $ERR = 0 ]; then
   flash_rw
   for N in $PL/CFW $PL/R00 $PL/R01 $PL/R02 $PL/R03 $R/mnt/hbuser/*/ro/Plugins/CFW $R/mnt/hbuser/*/ro/Plugins/R0[0-3]; do
    [ -d $N ] && { rm -f $N/*.manifest; rm -f $N/* $N/.*.new; $T rmdir $N; }
   done
   flash_ro
   if [ -f $PL/CFW/CFW.so ]; then echo "ERROR CFW_REMOVE"; ERR=1
   else rm -rf $C/apps/nbtmenu $C/data/nbtmenu; rm -f $C/runtime.so $C/libcicfw-* $C/pkg.sh $C/routes.ini; echo "CFW_REMOVED"; REBOOT=1
   fi
  fi
 fi
elif [ -f $PL/CFW/CFW.so ] && [ -f $C/apps/nbtmenu/active ]; then   # deleting the app in CFW is enough
 echo "ERROR OLD_NBT_MENU: the first test app is still active in CFW. Nothing was changed."
 echo "Use the stick nbt_usb_remove_cfw first, then insert this stick again."
 ERR=1
else
 # ---- 3b. install / update: the disk first, core.so last ----
 NEW=0
 $T same $P/skin.pak $H/skin.pak && $T same $P/$CORE $H/core.so || NEW=1
 case "$HDD" in ""|*[!0-9]*) echo "WARN HDD_FREE_UNKNOWN"; HDD=99999;; esac
 if [ $NEW = 1 ] && [ $HDD -lt 32768 ]; then echo "ERROR HDD_FULL $HDD"; ERR=1
 else
  $T mkdirs $H || ERR=1
  [ -f $H/pending ] && { echo "UNFINISHED last run"; flash_ro; REBOOT=1; }
  for N in version skin.pak core.so; do
   S=$P/$N; [ $N = core.so ] && S=$P/$CORE
   if [ $ERR = 1 ]; then echo "SKIP $N"
   elif $T same $S $H/$N; then echo "SAME $N"
   elif begin; $T copy $S $H/$N; then echo "INSTALLED $N"; [ $N = version ] || REBOOT=1
   else echo "ERROR COPY $N"; ERR=1
   fi
  done
 fi
 # ---- flash: only when NBT.* changed, all three staged and checked before any is replaced ----
 NEED=0
 for N in NBT.so NBT.xml NBT.manifest; do $T same $P/$N $F/$N || NEED=1; done
 if [ $ERR = 1 ]; then echo "SKIP FLASH (disk errors)"
 elif [ $NEED = 0 ]; then echo "FLASH_SAME"
 else
  FREE=$($T free $EFS)
  case "$FREE" in ""|*[!0-9]*) echo "WARN EFS_FREE_UNKNOWN"; FREE=64;; esac
  if [ "$FREE" -lt 64 ]; then echo "ERROR EFS_FULL $FREE"; ERR=1
  elif backup; then
   begin
   flash_rw
   if $T mkdirs $F && $T stage $P/NBT.so $F/NBT.so && $T stage $P/NBT.xml $F/NBT.xml &&
      $T stage $P/NBT.manifest $F/NBT.manifest; then
    for N in NBT.so NBT.xml NBT.manifest; do mv -f $F/$N.new $F/$N || ERR=1; done
    for N in NBT.so NBT.xml NBT.manifest; do $T same $P/$N $F/$N || ERR=1; done
    if [ $ERR = 0 ]; then echo "FLASH_INSTALLED"; REBOOT=1
    elif [ -n "$BK" ]; then
     for N in NBT.so NBT.xml NBT.manifest; do $T copy $USB/NBTBACKUP/$BK/$N $F/$N; done; echo "ERROR FLASH_VERIFY, RESTORED $BK"
    else wipe $F; echo "ERROR FLASH_VERIFY, REMOVED"
    fi
   else echo "ERROR FLASH_STAGE (flash unchanged)"; rm -f $F/*.new; [ -f $F/NBT.manifest ] || wipe $F; ERR=1
   fi
   chmod 555 $F/NBT.so 2>/dev/null
   flash_ro
  else ERR=1
  fi
 fi
 if [ $ERR = 0 ]; then
  alt
  [ -f $P/off ] && echo 1 > $H/off && echo "OFF"
  [ -f $P/on ] && rm -f $H/off && echo "ON"
  if [ -f $P/retry ]; then
   rm -f $P/retry; sync
   if [ -f $P/retry ]; then echo "WARN RETRY"; else rm -f $H/off; REBOOT=1; fi
  fi
  if [ $REBOOT = 1 ]; then
   [ -f $H/hung ] && rm -f $H/off
   rm -f $H/guard_* $H/hung
  fi
 fi
fi

# ---- 4. end ----
ls -l $F $H 2>&1
if [ $ERR = 1 ]; then echo "RESULT ERROR"; else echo "RESULT OK"; fi
# never into a half written state: after an error the CIC goes on as it is
[ -f $P/uninstall ] || [ $ERR = 0 ] || REBOOT=0
if [ $ERR = 0 ] && [ -f $H/pending ]; then
 rm -f $H/pending; sync
 [ -f $H/pending ] && { echo "WARN PENDING"; REBOOT=0; }
fi
if [ $REBOOT = 1 ]; then echo "REBOOTING"; sync; $T reboot; else echo "DONE_NO_REBOOT"; fi
sync
exit 0
