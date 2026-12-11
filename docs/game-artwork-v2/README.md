# Sega game artwork v2

All five installed games had the original v1 placeholder media. The illustrated
masters and system templates existed in source but had not reached the device.
The correction covers both A_KANOID ports, Lander1, Petris and Dungeons of Noudar.
All five v2 packages are now installed and their media was visually verified in
the native dashboard. Old cards are retained here for comparison.

Each package has 600x900 cover, 1280x720 card, 512x512 icon, 1920x620 text-free hero,
and a trimmed transparent title. The families use original console wordmarks:
Master System white grid/red, Game Gear black/colour slashes with readable light
letters, and 32X black/yellow. Original game art is retained where available;
previously generated masters and prompts are retained for missing artwork. No
new image generation was necessary for this correction.

Packages include source provenance, original/generated masters, artwork credits,
original ROM/source notices, the SIL-OFL Plus Jakarta Sans font and the renderer.
The bundled renderer reproduces all five images byte-for-byte from each extracted
package without PC font dependencies. All payload hashes, artwork sizes and alpha
bounds were checked. Every ROM, author source ZIP and existing licence notice is
unchanged against its installed v1 package. Emulator code was not modified.

These are local package updates; no public-store game releases were submitted.
The A_KANOID demos and the Game Gear beta are not being submitted as complete games.
Engine wordmark releases are separate from these game packages. Existing untracked
store screenshot directories were preserved without changes.

Native rows and installed media hashes are retained here. The hardware lock is
released. Future rebuild: `python tools/homebrew_art.py`, then the SDK package
command for each game. Installing multiple packages must wait for the game card
to return to READY after each install rather than using a fixed short delay.
