# Third-party components

Pinned revisions and local changes are recorded in vendor/*/UPSTREAM.json.
All engines include the unmodified MIT Pinstant SDK, pinned in SDK-PIN.json.

The 8-bit cores and PSG scheduler are MIT by TotalJustice; blip_buf is MIT by
Shay Green. The C blip implementation is used, not the LGPL C++ implementation.
A_KANOID by Toxa is MIT, original author ROMs unchanged. Each package includes
its original source archive and provenance hashes. Runtime notices are being
reviewed before release.

32X: PicoDrive is noncommercial only and requires complete modified sources.
PicoDrive incorporates FAME, CZ80, SH2, YM2612, SN76496 and other components;
their original notices remain in the included source tree. emu2413 is MIT,
zlib is zlib-licensed. This engine uses portable CPU interpreters, with JIT
allocation explicitly unavailable. Sega CD and Sega Pico are not exposed.
Dungeons of Noudar 3D by Daniel Monteiro, port haroldo-ok, is BSD-2-Clause;
its source and original art/music attribution are included in its package.

Lander1 by jmimu is GPL-3.0-or-later; its complete pinned source, original notices,
font credits, WLA-DX build commands and a rebuild script accompany the ROM.
Petris by bbbbbr is CC-BY-NC-SA-4.0; source distribution is explicitly required
by the author's terms and supplied. Its GBT Player MIT notice and attribution
are included; the Game Gear port's music functions are disabled upstream.
