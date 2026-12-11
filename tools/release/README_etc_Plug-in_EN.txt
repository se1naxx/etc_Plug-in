etc_Plug-in v@VERSION@ — official plugins for MusashiGB (MusashiGBProject)
For MusashiGB 0.8.3 or later

Contents
  plugins\cart_mbc7.dll              Tilt control (Kirby Tilt 'n' Tumble, MBC7)  version 1.0  md5 @MD5_CART@
#DUMPER#  plugins\dumper_musashi.dll         MusashiDumper (CheapDumperJP / MusashiRipper) version 2.0  md5 @MD5_CDJ@
  No ROMs are included. Use ROMs dumped from cartridges you own.

Installing
  1. Before extracting, right-click the zip -> Properties -> tick "Unblock" -> OK.
  2. Extract the zip.
  3. Copy the plugins folder over your MusashiGB folder.
     Only DLLs with the same names are replaced; other files (gb.dll, your saves) stay.
  4. Start MusashiGB and open Plugins -> Plugin info. You are done when it lists:
       Cartridge  cart_mbc7.dll
#DUMPER#       Dumper     dumper_musashi.dll  MusashiDumper 2.0
     If not, the reason is shown under "Not loaded" -- also when Windows or
     antivirus software blocked a DLL.

Tilt control (cart_mbc7.dll)
  - Used for games with the MBC7 cartridge type ($22), such as Kirby Tilt 'n' Tumble.
  - Connect a DualShock 4 by USB and tilt it. Bluetooth does not deliver motion data.
  - Run Emulation -> Calibrate tilt... once first.
  - During play, a short touchpad press re-levels the controller.

#DUMPER#MusashiDumper (dumper_musashi.dll)
#DUMPER#  - Named dumper_cheapdumperjp.dll up to 1.4. When you switch, delete the old dumper_cheapdumperjp.dll.
#DUMPER#  - Reads ROMs, saves and clocks and restores saves with the CheapDumperJP dumper (earlier firmware or MusashiRipper).
#DUMPER#  - Use "MusashiDumper..." in the Dump ROM menu.
#DUMPER#  - ROM and save dumps have been tested on hardware.
#DUMPER#  - Save restore needs firmware that supports it. With such firmware, restores to Kirby Tilt 'n' Tumble
#DUMPER#    (MBC7, 256 bytes) and a normal 8 KB save were verified on hardware.
#DUMPER#    With firmware that does not support it, it stops after about 15 seconds with
#DUMPER#    a message that the firmware may not support restore, and nothing is written to the cartridge.
#DUMPER#  - Before a restore the save is kept as .sav.bak, and after it the save is read back
#DUMPER#    and compared (done by MusashiGB itself).
#DUMPER#
Safety
  A plugin runs inside MusashiGB with the same rights as MusashiGB.
  Check that your DLLs' md5 match the values above (PowerShell:
  Get-FileHash plugins\*.dll -Algorithm MD5). Only install DLLs from sources you trust.

License and requests
  MIT License. Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
  Request: please do not use this software for harmful purposes.
           If you create a plugin, please include the MusashiGBProject credit.
  Sources and the plugin guide are in the etc_Plug-in repository on GitHub.
