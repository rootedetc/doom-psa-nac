<div align="center">

# DOOM on NAC

**Playable DOOM inside Peugeot / PSA NAC infotainment (Wave 3 → Wave 4)**

![Firmware](https://img.shields.io/badge/firmware-44.07.33.32-blue)
![Arch](https://img.shields.io/badge/arch-ARMv7%20Cortex--A9-orange)
![UI](https://img.shields.io/badge/UI-QtQuick%202.0%20%2F%20UiKit%201.0-41cd52)
![Nactopus](https://img.shields.io/badge/Nactopus-v1%20ready-purple)

</div>

**DOOM on NAC** integrates [`doomgeneric`](https://github.com/ozkl/doomgeneric) directly into the Peugeot / PSA NAC head unit under **Applications → Vehicle Apps → DOOM** (or **Connectivity**). It runs as a static ARMv7 process, renders to `tmpfs` (`/tmp/nac-doom`), and never overwrites stock UI files on disk.

<p align="center">
  <img src="assets/gameplay.png" alt="DOOM running on PSA NAC" width="85%" />
</p>
<p align="center">
  <img src="assets/menu-tile.png" alt="DOOM tile in Applications › Vehicle Apps" width="85%" />
</p>

> **Bench Prototype Notice:** Vehicle operation and reverse-camera priority remain unverified. Use an isolated bench or emulator.

## Installation

### 1. Nactopus (Recommended)

Install it directly through **[Nactopus](https://github.com/rootedetc/Nactopus)**, enable it, and reboot the unit.

### 2. Manual Script

Copy `dist/bin/nac-doom-armv7`, `system/`, `pages/`, `icons/`, `qml/`, and `wad/` to the target unit (keeping the directory structure), place a trusted executable at `/opt/nac-doom/system/is-parked`, and run as `root`:

```sh
sh system/install.sh && reboot
```

To uninstall a manual install:

```sh
sh system/uninstall.sh && reboot
```

## Using the Real DOOM WAD

The repo doesn't bundle copyrighted id Software WADs. To play real DOOM instead of Freedoom, copy your WAD into `/opt/nac-doom/wad/`:

- **Shareware DOOM (Episode 1):** save as `doom1.wad`
- **Full DOOM / DOOM II (if owned):** copy as `doom1.wad` and remove `freedoom1.wad` if present

`nac-doom` automatically loads `doom1.wad` before falling back to `freedoom1.wad`.

## Controls

| Action | Touch UI | USB Gamepad (`/dev/input/js0`) |
| :--- | :--- | :--- |
| **Move / Steer** | Left D-pad | Axes `0` / `1` |
| **Use / Open** | Use button | Button `0` |
| **Fire** | Fire button | Button `1` |
| **Run** | — | Button `2` |
| **Cycle Weapon** | Weapon button | Button `3` |
| **Strafe Left / Right** | — | Buttons `4` / `5` |
| **Automap** | — | Button `6` |
| **Menu / Escape** | Enter button | Button `7` |

## Safety

- **Parking interlock required:** Launch is blocked unless `/opt/nac-doom/system/is-parked` exits `0`.
- **Auto-pause on screen hide:** Touch input is released and the engine pauses when the host hides the screen (e.g. reverse camera).
- **Reversible:** Stock pages are only bind-mounted, never modified on disk.

## Building from Source

Requires Bash, Python 3, Git, [Zig](https://ziglang.org/), your matching stock QML directory, and an IWAD at `wad/doom1.wad` or `wad/freedoom1.wad`.

```sh
bash tools/fetch_sources.sh
bash tools/build.sh nac
python3 tools/make_icons.py icons
python3 tools/make_pages.py /path/to/stock pages               # Vehicle Apps tab
# python3 tools/make_pages.py /path/to/stock pages connectivity  # Connectivity tab
python3 tests/verify_project.py
```
