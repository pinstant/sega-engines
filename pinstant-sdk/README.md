# Pinstant SDK

The SDK for **Pinstant**, a bare-metal games console OS for the Raspberry
Pi 400. There is no Linux underneath: your game is a small AArch64 program
that the Pinstant kernel loads from the SD card and runs on the bare
hardware, with the V3D GPU, the HVS display and the keyboard.

The SDK gives you:

- a thin, versioned **kernel ABI** ([`pin_abi.h`](include/pinstant/pin_abi.h)),
  shaped like Linux DRM v3d for the GPU;
- the runtime that links **into** your game: **libpin** (entry, input, saves,
  2D framebuffer, C++ runtime), a small **libc** and **libm**, **pgl** (an
  OpenGL 1.1 subset on the GPU), and **libpinsys** for dashboards;
- **C, C++ and Rust** support;
- the **`pin`** tool: create, build, check, package, run and publish;
- samples and a full **Quake** port.

## Quick start

```sh
# needs Python 3.8+, LLVM 15+ (clang, ld.lld, llvm-ar), and pip install zstandard
python tools/pin.py doctor
python tools/pin.py new com.example.mygame
cd mygame
python ../tools/pin.py build
python ../tools/pin.py package             # dist/com.example.mygame-1.tar.zst
python ../tools/pin.py run --card E:       # copy into the card's inbox
```

Put `tools/` on your `PATH` to type `pin build` instead. Full walkthrough:
[docs/getting-started.md](docs/getting-started.md).

```c
#include <pinstant/pin.h>

int pin_main(int argc, char **argv)
{
    struct pin_fb fb;
    pin_fb_init(&fb, 640, 360);
    while (!pin_quit_requested()) {
        pin_input_update();
        pin_fb_clear(&fb, PIN_RGB(16, 24, 48));
        pin_fb_text(&fb, 16, 16, 2, PIN_RGB(255, 255, 255), "Hello, Pinstant");
        pin_fb_present(&fb);
    }
    return 0;
}
```

## Layout

| Path | What |
|---|---|
| `include/pinstant/` | `pin_abi.h` (kernel ABI), `pin.h` and friends (libpin), `pinsys.h` (libpinsys), `pin_shell.h` (draft) |
| `include/GL/`, `include/pgl/` | pgl: OpenGL 1.1 subset headers |
| `include/c++/` | freestanding C++ subset headers |
| `runtime/` | sources of libpin, libc, libm, pgl, the V3D back-end and libpinsys |
| `lib/aarch64/` | built libraries (made by `pin build` / `pin sdk`) |
| `ldscripts/pinstant.ld` | linker script for the static PIE game image |
| `rust/` | Rust crates: `pinstant-sys`, `pinstant`, `pinstant-gl` |
| `tools/pin.py` | the `pin` command (`tools/pin`, `tools/pin.cmd`) |
| `tools/pinpkg/` | package builder and manifest/art validator |
| `tools/pinpub/` | marketplace publishing CLI |
| `tools/shaders/` | reference tooling that regenerates pgl's precompiled GPU shaders |
| `samples/` | `hello`, `hello-cpp`, `hello-rust`, `saves`, `triangle`, `triangle-rust`, `shell` |
| `games/` | complete reference games: **Snake** (C) and **2048** (Rust), plus engine-run homebrew; see [games/README.md](games/README.md) |
| `ports/quake/` | Quake (GLQuake) port, GPL-2.0 |
| `apps/dashboard/` | the official dashboard (being moved here) |
| `tests/host/` | host tests for libpinsys |
| `docs/` | documentation |

## Languages

| Language | How | Example |
|---|---|---|
| C | default; clang, C11-style freestanding | `samples/hello`, `samples/triangle`; a full game: `games/snake` |
| C++ | `.cpp` sources; C++17 by default; no exceptions, no RTTI; a small STL subset | `samples/hello-cpp` |
| Rust | `no_std` + `alloc`, Cargo staticlib, crates in `rust/` | `samples/hello-rust`, `samples/triangle-rust`; a full game: `games/2048`; [docs/rust.md](docs/rust.md) |

## Documentation

| Doc | About |
|---|---|
| [getting-started.md](docs/getting-started.md) | install, `pin` commands, project layout, `pin.json` |
| [architecture.md](docs/architecture.md) | kernel/game split, boot, memory, GPU model, lifecycle |
| [abi-reference.md](docs/abi-reference.md) | every kernel ABI entry, errors, structs, versioning |
| [graphics-pgl.md](docs/graphics-pgl.md) | 2D framebuffer and the pgl GL subset |
| [input.md](docs/input.md) | keyboard, key codes, lifecycle events |
| [files-and-saves.md](docs/files-and-saves.md) | file roots, libc files, saves, cloud sync |
| [packaging.md](docs/packaging.md) | package format, manifest, versions, deltas, art |
| [publishing.md](docs/publishing.md) | marketplace, `pin publish`, licences |
| [porting-guide.md](docs/porting-guide.md) | porting a C engine (Quake as the example) |
| [rust.md](docs/rust.md) | Rust games |
| [making-a-shell.md](docs/making-a-shell.md) | writing a dashboard; libpinsys |
| [making-an-engine.md](docs/making-an-engine.md) | engines (emulators, runtimes), engine-run games, overlay tab, save states, libretro |
| [versioning.md](docs/versioning.md) | ABI and SDK versions, freeze rules, compatibility checks |
| [for-ai-agents.md](docs/for-ai-agents.md) | the rule list for AI coding agents |
| [marketplace-api.md](docs/marketplace-api.md) | marketplace HTTP API and `pinpub` |

Also: [CHANGELOG.md](CHANGELOG.md), [CONTRIBUTING.md](CONTRIBUTING.md),
[THIRD_PARTY.md](THIRD_PARTY.md).

## Licence

- The SDK is **MIT** ([LICENSE](LICENSE)). Every package gets the notice as
  `licenses/pinstant-sdk.txt` automatically.
- **Games may use any licence.** See [docs/publishing.md](docs/publishing.md#licences).
- Some SDK files are derived from MIT-licensed Mesa code, and libpinsys
  includes the zstd decoder under its BSD licence. See
  [THIRD_PARTY.md](THIRD_PARTY.md).
- `ports/quake/` is GPL-2.0 (id Software's Quake source). It is not part of
  the MIT SDK.

## Status

- SDK version **1.0.0** (unreleased), SemVer.
- Kernel ABI v1 is **1.0-rc7 and not frozen**. It freezes once Quake runs as a
  package on hardware; after that it is append-only.
- Hardware: the kernel-side loader has landed. The Quake package builds. It
  has **not yet been verified running as a package on hardware**.
- v1 kernel limits: one display plane, synchronous GPU submits, no audio
  (`PIN_E_NOSYS`), no network for apps yet, no hardware isolation (EL2).
  See [docs/abi-reference.md](docs/abi-reference.md#v1-kernel-limits-as-built).
