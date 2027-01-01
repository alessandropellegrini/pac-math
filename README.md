# Pac-Math

A classic arcade-style **Pac-Man** game for the **Nintendo Wii** (1st edition), **WebAssembly** (browser), and **Game Boy Advance**, designed to help kids practice multiplication tables and math operations.

Periodically, a random multiplication/operation appears in the top banner and four candidate numbers spawn across the maze: one correct answer and three plausible distractors. Eat the right product to earn a bonus and turn the ghosts edible!

![Pac-Math Icon](apps/pacman_math/icon.png)

## Gameplay

![Pac-Math Gameplay](assets/gameplay.gif)

## Features

- **Triple Target**: One C game core compiles natively to Nintendo Wii homebrew (`dist/wii/apps/pacman_math/boot.dol`), WebAssembly (`dist/web/pacman.wasm`), and Game Boy Advance (`dist/gba/pacman.gba`).
- **Game Modes**:
  - `ALL 2-10` *(default)*
  - `ALL 1-12`
  - `ALL 4 OPS` *(mixed `+`, `-`, `×`, and exact `÷`)*
  - Individual tables: `TABLE x2` through `TABLE x12`
  - `NO MATH` *(classic Pac-Man without quizzes)* — limited to **2 consecutive games**; completing a math game (or clearing a level in math mode) re-enables it.
- **Bonus & Malus Rules**:
  - **Correct answer**: `+500` pts and all active ghosts turn edible for 8 seconds.
  - **Wrong answer (1P)**: `-200` pts (min `0`), `OOPS! AxB=C` learning hint, and ghosts speed up (`1.35×`) for 8 seconds.
  - **Wrong answer (2P)**: `-200` pts (min `0`), `P1:/P2: AxB=C` hint, and only the player who picked the wrong number is slowed (`0.60×`) for 6 seconds.
  - **Expired question**: `-50` pts (min `0`), `TIME! AxB=C` hint, and a brief ghost speed-up (`3s`).
  - **Eating a frightened ghost**: escalating `+200 / +400 / +800 / +1600` pts, `+1.5s` bonus fright time (up to `8s`), and clears any active malus/slow penalty.
- **1-Player & 2-Player Simultaneous Modes**:
  - **P1** (Yellow) and **P2** (Lime) race on the same maze with separate scores, lives, and independent respawns with brief invulnerability.
- **Persistence**: Saves high score, top-5 leaderboard, and remaining `NO MATH` games to `sd:/apps/pacman_math/save.dat` (Wii via `libfat`) or `localStorage` (WebAssembly).

## Source Layout

```text
include/                # Shared headers & 8x8 arcade font (font8x8.h)
source/
  core/                 # Platform-independent C99 game logic & save parser
  platform/
    wii/                # Nintendo Wii (libogc: GX, WPAD/PAD, ASND, libfat)
    wasm/               # WebAssembly (Emscripten: Canvas 2D, Web Audio, HTML5 input)
    gba/                # Game Boy Advance (devkitARM: Mode 4, PSG audio, SRAM)
tests/                  # Host-side C99 unit tests
tools/                  # Homebrew Channel icon generator
dist/                   # Final build outputs (wii/, web/, gba/)
```

## Controls

### Nintendo Wii
| Controller | Movement | Confirm / Start | Pause | Exit |
| :--- | :--- | :--- | :--- | :--- |
| **Wiimote + Nunchuk** | Nunchuk stick or D-pad | `A`, `Z`, or `C` | `+` | `HOME` |
| **Wiimote (Sideways)** | Sideways D-pad | `2` or `A` | `+` | `HOME` |
| **Wiimote (Vertical)** | D-pad *(press `-` to toggle Sideways ↔ Vertical)* | `2` or `A` | `+` | `HOME` |
| **Classic Controller** | Left stick or D-pad | `A` | `+` | `HOME` |
| **GameCube Controller** | Main stick or D-pad | `A` | `START` | — |

### WebAssembly (Browser)
- **P1**: Arrow keys *(or `WASD` in 1P mode)*
- **P2**: `WASD`
- **Confirm / Start**: `Enter` or `Space` (`Shift` also works for P2)
- **Pause**: `P` or `Esc`

### Game Boy Advance
- **Move / Select table**: D-pad
- **Start / Confirm**: `A` or `Start`
- **Pause**: `Start`

On the **title screen**, use **Up/Down** to switch between `PLAYERS` and `TABLES` (Wii/Web), **Left/Right** to change the selection, and **Start** to play.

## Building from Source

### Prerequisites
1. **Wii toolchain (devkitPro)** *(required for `make wii` / `make sd`)*:
   - Install [devkitPro](https://devkitpro.org/wiki/Getting_Started) and the `wii-dev` package via `dkp-pacman` (`dkp-pacman -S wii-dev`).
   - Export `DEVKITPRO=/opt/devkitpro`, `DEVKITPPC=${DEVKITPRO}/devkitPPC`, and add `${DEVKITPRO}/tools/bin:${DEVKITPPC}/bin` to `PATH`.
   - *(Optional)* Install [Dolphin Emulator](https://dolphin-emu.org/) to run `boot.dol` locally.
2. **GBA toolchain (devkitPro)** *(required for `make gba`)*:
   - Install `gba-dev` via `dkp-pacman` (`dkp-pacman -S gba-dev`).
   - Export `DEVKITARM=${DEVKITPRO}/devkitARM` and add `${DEVKITARM}/bin` to `PATH`.
3. **WebAssembly toolchain (Emscripten)** *(required for `make web` / `make serve`)*:
   - Install [Emscripten](https://emscripten.org/docs/getting_started/downloads.html) so `emcc` is available in `PATH`.
4. **Host tools**:
   - `make`, `python3` (for standalone HTML bundling, icon generation, and `make serve`), and a C99 compiler (`clang` for `make test`).

### Make Targets
```bash
make        # Build Wii, WebAssembly, and GBA deliverables under dist/
make wii    # Build Nintendo Wii package (dist/wii/apps/pacman_math/)
make web    # Build WebAssembly bundle (dist/web/)
make gba    # Build Game Boy Advance ROM (dist/gba/pacman.gba)
make test   # Run host-side C99 unit tests (clang -Wall -Wextra -Werror)
make sd     # Build Wii package + icon.png and verify dist/wii/apps/pacman_math/
make run    # Launch dist/wii/apps/pacman_math/boot.dol in Dolphin Emulator
make serve  # Build WebAssembly and serve dist/web/ on http://localhost:8080
make clean  # Remove all build and dist artifacts
```

> **Note (Standalone vs. Server)**: You can double-click `dist/web/pacmath_standalone.html` directly with no server (`file://`). `localStorage` persistence works on `file://` in Chrome and Firefox; Safari may isolate or restrict `file://` storage, so use `make serve` (`http://localhost:8080`) for guaranteed persistent `localStorage` across all browsers.

## Deploying to a Nintendo Wii SD Card

1. Run `make sd`.
2. Copy `dist/wii/apps/pacman_math/` onto your SD card:
   ```text
   SD:/apps/pacman_math/boot.dol
   SD:/apps/pacman_math/meta.xml
   SD:/apps/pacman_math/icon.png
   ```
3. Insert the SD card into the Wii, open the **Homebrew Channel**, select **Pac-Math**, and press **Load**.
