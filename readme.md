# Vulpes Noctis

*A tale of the fox of the night.* A dark-fantasy top-down action adventure, running on
**PixelFox**, a game engine written from scratch in C++20 where **every pixel is drawn on the
CPU**. The GPU is only used to put the finished frame on screen.

![Title](docs/title.png)

| | |
|---|---|
| ![Dialogue](docs/dialogue.png) | ![Gameplay](docs/gameplay.png) |
| ![Skill tree](docs/skills.png) | ![Boss](docs/boss.png) |

## The game

Ashborn, a spirit of cinder, has broken free of his chains and shattered the Moon Stone. Its three
shards fell into the Noctis Wood, and without their light the forest is rotting. You are Noctis,
the last of the Night Foxes.

- **Three zones, three guardians.** The Bone Ruins, the Rotting Grove and the Ember Marsh each hide
  a Moon Shard guarded by an elite. Recover all three to break the seal on the Cinder Crater.
- **A boss with two phases.** Ashborn slams the ground, then answers with rings of fire at half health.
- **Fast combat.** A three-hit sword combo with a buffered input, a dash with invulnerability frames
  and dash-cancelling, mouse- or stick-aimed bolts, hit-stop, screen shake, knockback and damage numbers.
- **A 15-node skill tree** in three branches (Blade, Arcane, Agility): crescent waves, whirlwinds,
  piercing and triple bolts, a starfall ring, dash blades, exploding afterimages and more.
- **Branching dialogue** with portraits, quests (main story and side quests), a merchant, potions,
  and two endings.
- **Shrine checkpoints** and a versioned save file that is written atomically.
- Keyboard + mouse or XInput gamepad (bindings editable in `controls.ini`), settings for display, effects and volume.

### Controls

| Action | Keyboard / mouse | Gamepad |
|---|---|---|
| Move | WASD / arrows | Left stick / d-pad |
| Attack (aim with the mouse) | Left mouse / J | X |
| Cast | Right mouse / K | RT |
| Dash | Space / Shift | A |
| Potion | Q | LB |
| Interact | E | Y |
| Skill tree | Tab / I | Back |
| Pause | Esc | Start |
| Profiler, fullscreen, screenshot | F3, F11 (or Alt+Enter), F12 | |

## The engine

```
 Game thread (60 Hz fixed ticks)            Render thread                     Worker threads (1 per core)
 ┌─────────────────────────────┐  draw list ┌───────────────────────────┐    ┌─────────────────────────┐
 │ input → flecs systems →     │ ─────────▶ │ bin → geometry → shadows  │ ─▶ │ 64x40 screen tiles,     │
 │ build draw list (sprites,   │  (double   │ → lighting → bloom →      │    │ disjoint memory, no     │
 │ lights, UI, post settings)  │  buffered) │ tonemap → UI → present    │    │ locks inside a frame    │
 └─────────────────────────────┘            └───────────────────────────┘    └─────────────────────────┘
```

- **Tile-based software renderer** (`PixelFoxEngine/include/pixel_engine/gfx`). Sprites are binned
  into 64x40 screen tiles and each tile is drawn by one job, so the thread count never changes a
  single pixel (a test checks that one thread and sixteen threads produce identical images).
- **Lighting on the CPU**: normal-mapped point lights, soft 2D shadows from a polar shadow map per
  light, emissive sprites, bloom at quarter resolution, ACES tonemapping, colour grading, vignette,
  an ordered 4x4 dither, and an optional CRT filter.
- **AVX2** span blending and tonemapping, chosen at runtime with a scalar fallback.
- **Job system** with an atomic work counter and short spinning between dispatches, one thread per
  physical core (SMT siblings made the slowest frames worse).
- **Game logic on flecs** (ECS): movement and collision, a BFS flow field for enemy pathing,
  AI state machines, hitboxes, projectiles, loot and animation are all systems.
- **Own audio mixer**: every voice is mixed in software (volume, pan, pitch resampling, loop
  points, fades, buses, soft clipping) into one XAudio2 stream; WAV and OGG (stb_vorbis).
- **Crash reporter**: a symbolised stack trace and a minidump are written on any crash, plus a
  session log for bug reports.

### Performance

Renderer benchmark (`PixelFoxSandbox.exe --bench`) on a Ryzen 9 9950X: 640x360, 1,731 sprites,
49 lights, soft shadows, bloom, grading and dither.

| Configuration | Frame time | FPS |
|---|---|---|
| 1 thread, scalar | 15.2 ms | 66 |
| 1 thread, AVX2 | 12.4 ms | 81 |
| 8 threads, AVX2 | 2.5 ms | 401 |
| 1 thread per core (16), AVX2 | **1.5 ms** | **650** |
| same, lighting off | 0.4 ms | 2,473 |

The game itself renders at 480x270 and is shown at an exact 2x, 3x or 4x.

## Building

Requirements: Windows 10/11, Visual Studio 2022, CMake 3.25+, [vcpkg](https://vcpkg.io) with
`VCPKG_ROOT` set. Dependencies (flecs, GoogleTest, nlohmann-json, stb) are installed by vcpkg.

```
cmake --preset default
cmake --build --preset release
ctest --preset release
```

The game is `build/default/VulpesNoctis/Release/VulpesNoctis.exe`. Saves, settings, logs and
screenshots go to `%LOCALAPPDATA%\VulpesNoctis`. Start with `--dev` for debug keys.

## Project layout

| Folder | What |
|---|---|
| `PixelFoxEngine` | Engine: app loop, renderer, presenter, jobs, input, window, audio, crash handler |
| `PixelFoxCore`, `PixelFoxMath` | Header-only containers and maths |
| `VulpesNoctis` | The game: ECS components and systems, world generation, dialogue, UI, saves |
| `VulpesNoctis/assets` | Art, audio and data (`data/dialogue.json`, `data/tiles.json`) |
| `PixelFoxSandbox` | Renderer sandbox and benchmark |
| `PixelFoxGTests` | Tests: containers, maths, renderer, jobs, input, audio, gameplay, saves, a soak test |
| `tools` | Asset import scripts |

## Credits

- Code: Niffoxic (Harsh Dubey).
- Characters, monsters, portraits, tiles and icons: [Ninja Adventure Asset Pack](https://pixel-boy.itch.io/ninja-adventure-asset-pack)
  by Pixel-boy and AAA, CC0 1.0 (see `VulpesNoctis/assets/art/CREDITS.txt`).
- Sound effects and music were generated locally (a retro synthesiser and ACE-Step 1.5, MIT); each
  file keeps a sidecar with its settings (`VulpesNoctis/assets/audio`).
- Libraries: [flecs](https://github.com/SanderMertens/flecs) (MIT), [GoogleTest](https://github.com/google/googletest) (BSD-3),
  [nlohmann/json](https://github.com/nlohmann/json) (MIT), [stb_vorbis](https://github.com/nothings/stb) (public domain / MIT).

The code is released under the MIT licence (`LICENSE.txt`).

Windows builds are signed for free through SignPath: see the [code signing policy](CODE_SIGNING_POLICY.md).
