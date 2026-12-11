
## ROM artwork collection, December 2026

`python tools/homebrew_art.py` renders each game from its retained `artwork/layout.json`, illustration and transparent title. Cover, card, icon, hero and logo share a console-specific template; heroes carry no text. Original game artwork and wordmarks take priority when usable source artwork can be found. Missing illustrations/titles are made with the built-in ImageGen tool, with prompts retained beside the masters. Each game ships `artwork/provenance.json`, the retained inputs, layout and renderer. ROM and source licences remain separate from generated presentation artwork.

Styles: NES black label and red rule; SNES grey shell with purple accents; Mega Drive black grid and silver console header; Master System white grid; Game Gear black with three colour slashes; 32X black and yellow spine. No official approval seal is reproduced. Game Boy, Game Boy Color and Atari packages retain their already consistent published sets.

Research: upstream repositories and source archives were inspected, plus web searches for original covers and wordmarks. Author links are retained in each game's artwork provenance. Lander1 uses jmimu's original GPL cover illustration and title; Petris uses bbbbbr's CC-BY-NC-SA cartridge illustration and title; Noudar retains the BSD source logo with a generated illustration. Existing Mega Drive ImageGen scenes and the licensed Kid Chameleon artwork/wordmark are retained. Kid Chameleon remains labelled licensed rather than homebrew.

## Engine wordmarks, 7 December 2026

Engine v2 packages use the supplied Sega Master System, Game Gear and 32X
wordmarks for both listing and system logos. Rebuild them with
`python tools/wordmark.py`. Original PNG bytes remain in
`engines/<system>/media/wordmark-original.png`; output/source hashes and the
transformation are recorded in `wordmark-source.json`. Game Gear uses light
lettering on transparent backgrounds so its supplied black letters remain
readable on the dark dashboard. Letter shapes/alpha and coloured slashes are
preserved. Other source colours are unchanged. Existing box art is retained.

Source exports contain the engine sources and engine artwork; independent ROM
packages and store screenshots are excluded from the engine source archive.

## Installed game artwork correction, 7 December 2026

The Pi still had original v1 placeholder game media for both A_KANOID ports,
Lander1, Petris and Dungeons of Noudar. Prepared illustrated assets had not reached those packages.
Game v2 uses the retained original/generated masters in the established fixed
families: Master System white grid/red details, Game Gear black with colour slashes
and its proper light-lettering mark, and 32X black/yellow framing. Game Gear's
original source mark remains in artwork/original; display provenance is retained.

The renderer now bundles Pinstant's SIL-OFL Plus Jakarta Sans instead of falling
back to a PC font. Font, renderer, input masters, credits and notices ship in each
package. Extract a package and run `python artwork/homebrew_art.py --project .`
to reproduce all five images without external fonts. Applicable ROM/source notices
are unchanged. A_KANOID is labelled as a demo and remains local-only under the
complete-game store policy. This correction covers all five installed games, including Lander1 and Petris.
