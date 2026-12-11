# Sega cartridge engines for Pinstant

Three on-device engines under madninja: Master System, Game Gear and 32X.
SDK snapshot: SDK-PIN.json. Each engine has its own manifest under engines/.
Master System and Game Gear use MIT TotalSMS, scheduler, SN76489 and blip_buf.
32X uses PicoDrive under its noncommercial source-redistribution licence. The
user confirmed this console/store is an entirely noncommercial hobby project.

Licensed, original author ROMs and source/provenance are under games/. The
8-bit A_KANOID ports by Toxa are silent paddle-juggling games. Master System
also includes jmimu’s GPL Lander1, assembled from pinned source; Game Gear
includes bbbbbr’s CC-BY-NC-SA Petris beta (silent port). Both source archives
and licence/attribution notices are included. No Sega BIOS,
commercial cartridge data or off-device emulation is bundled.

Build with python tools/source.py, then python pinstant-sdk/tools/pin.py package
engines/mastersystem (or engines/gamegear, engines/32x). Run python host/check8.py
and python host/check32.py for actual-core host verification. Device testing and
store screenshots are still pending. Nothing from this project is published yet.
