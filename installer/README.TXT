NBT skin @VERSION@ - USB stick for BMW CIC (F-series, CIC HIGH, 1280x480)
The main menu of the CIC in the look of NBT. Nothing of BMW is changed or replaced.

Only while the car is parked.

Before you start
- The car's coding must have REMOTE_HMI = aktiv.
- The old test app "NBT Menu" must be deleted in CFW first. CFW itself may stay;
  nbt_usb_remove_cfw.zip removes it, too.
- Use an empty FAT32 stick. Put the contents of the zip in its root folder:
  copie_scr.sh, README.TXT and the NBTSKIN folder.
- Prepare a second stick with the uninstall package before you install.

Install or update
1. Start the engine and wait until the CIC has fully started.
2. Insert the stick. The CIC runs copie_scr.sh by itself. Leave the stick in and the engine on
   until the CIC restarts by itself: up to three minutes, and nothing is seen on the screen before that.
3. The CIC restarts. 15 to 40 seconds after its start the main menu looks like NBT.
   Take the stick out when it restarts. If it was cut off, put the stick in again: it finishes the work.
4. The report is NBTINSTALL.TXT on the stick. RESULT OK means everything worked.

Logs: put the same stick in again when the CIC has started. It copies the logs to NBTLOGS on
the stick, changes nothing and does not restart the CIC.

The Settings menu has a new row "NBT menu". It opens a page: "On" is the NBT look, "Off" is the look of the CIC.

If the CIC restarts, or goes off a few seconds after its start, two times in a row, the skin waits
until the CIC has run for some seconds and then tries again by itself. "On" (after "Off", if the dot is already there) in the row "NBT menu" starts it at once. If it stays off, put the install stick in again and
send NBTINSTALL.TXT and the NBTLOGS and NBTCRASH folders.

Remove: the uninstall stick deletes all files of the skin and restarts the CIC.
