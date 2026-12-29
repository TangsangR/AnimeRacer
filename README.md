# AnimeRacer 🏎️💨

A tiny cel-shaded anime street racer I built for fun and practice — no engine, no fancy runtime stuff, just C++17 + Win32 + OpenGL 1.1 and good vibes.

I wanted to make something cool from scratch, mess around with game dev basics, and see how far I could push a simple native Windows build. Also grabbed some free car models from [Pixabay](https://pixabay.com/) to get the garage rolling. Big W for free assets.

## Quick start (no build needed)

Want to just play it?

**Option A — installer:** grab `installer/AnimeRacer-Setup-1.1.0.exe` (or the release asset) and run it. It installs the game, adds a Start Menu shortcut and a desktop icon, and comes with an uninstaller.

**Option B — portable:** keep `AnimeRacer.exe` and the `assets/` folder together and run `AnimeRacer.exe`.

That’s it. No extra DLL circus. Just launch and race. 🏁

> Windows 7 SP1 or newer, 64-bit recommended. If a model fails to load for some reason, the game falls back to a built-in boxy car so it still runs.

## What’s in the game

- **5 tracks** with their own mood: City Highway, Sakura Pass, Sunset Beach, Neon Night, Storm Ridge
- **6 cars** to unlock/buy, with different stats and paint options
- **Arcade racing feel**: drift to charge nitro, pop a mini-turbo, and yeet around corners
- **Full little game loop**: main menu, track select, garage/shop, settings, pause, results, save data
- **Toon-ish look**: flat colors, bold outlines, chunky scenery, speed lines, smoke puffs
- **Procedural soundtrack**: a full in-code music engine (bass, arpeggio, drums) with its own theme per track, plus engine/boost/crash/click sounds — all synthesised at runtime, still zero audio files
- **Speed you can feel**: dynamic FOV, camera pull-back and shake, radial speed streaks, pitch-tracked engine tone
- **Lightweight build**: native Win32 app, no engine, no extra DLL drama

## Controls

| Action | Keys |
| --- | --- |
| Accelerate | `W` / `Up Arrow` |
| Brake / reverse | `S` / `Down Arrow` |
| Steer | `A` / `D` or `Left` / `Right Arrow` |
| Handbrake drift | `Space` |
| Nitro | `Shift` |
| Pause / resume | `Esc` |
| Restart race (pause menu) | `R` |
| Toggle fullscreen | `F11` |
| Menus | Mouse, or `Up`/`Down` + `Enter` · `Left`/`Right` on sliders and track cards |

**Pro tip:** hold a drift, charge that nitro, let go, and enjoy the mini-turbo. 😤

## Make the installer (optional)

An [Inno Setup](https://jrsoftware.org/isdl.php) 6 script ships in `installer.iss`.

```bat
make_setup.bat
```

That compiles `installer.iss` and drops `installer\AnimeRacer-Setup-<version>.exe` next to the project. Bump `MyAppVersion` at the top of the `.iss` for a new release.

## Make the installer (optional)

An [Inno Setup](https://jrsoftware.org/isdl.php) 6 script ships in `installer.iss`.

```bat
make_setup.bat
```

That compiles `installer.iss` and drops `installer\AnimeRacer-Setup-<version>.exe` next to the project. Bump `MyAppVersion` at the top of the `.iss` for a new release.

## Build it yourself (optional)

If you want to tweak stuff and rebuild, you’ll need `g++` (MinGW-w64 / MSYS2 UCRT64) on Windows.

From the project folder:

```bat
build.bat
```

Or manually:

```bat
g++ -std=c++17 -O2 -mwindows -static-libgcc -static-libstdc++ ^
  -I src -I deps ^
  src/main.cpp src/game.cpp src/render.cpp src/glb.cpp src/json.cpp src/audio.cpp ^
  -o AnimeRacer.exe ^
  -lopengl32 -lglu32 -lwinmm -luser32 -lgdi32 -lkernel32
```

## Save data

The game creates/updates `save_data.json` for coins, unlocks, settings, best laps, etc. (local progress stuff).

## Project layout

```text
assets/models/   # car models (.glb)
deps/            # small dependencies (like stb_truetype)
src/             # game code (window, render, game logic, audio, glb/json helpers)
build.bat        # Windows build script
AnimeRacer.exe   # prebuilt Windows executable (ready to run)
```

## Assets / credits

- Free car models sourced from [Pixabay](https://pixabay.com/) (used for practice/fun in this project).
- Current bundled models in `assets\models`:
  - `quaternius_cc0-suv-1402.glb`
  - `ergoninane-fast-71.glb`
  - `ergoninane-fast-72.glb`
  - `ergoninane-fast-74.glb`

If you swap models, keep the same names or update the code.

## Why this exists

Honestly? Just for the fun of it.

I wanted to practice C++/game-dev fundamentals, build a complete little playable thing, and learn by actually shipping something instead of overthinking it. It’s not trying to be a AAA racer — it’s a scrappy passion/practice project, and that’s the charm.

## Notes

- Built for Windows.
- Uses OpenGL 1.1 fixed-function rendering (simple and old-school on purpose).
- Font is pulled from common Windows fonts at startup (no bundled font file needed).

If you check this out, hope it makes you smile a bit. And if you break the lap record... respect. 🏁
