<div align="center">

# DOOM on NAC

**Playable DOOM inside Peugeot / PSA NAC infotainment (Wave 3 → Wave 4)**

![Firmware](https://img.shields.io/badge/firmware-44.07.33.32-blue)
![Arch](https://img.shields.io/badge/arch-ARMv7%20Cortex--A9-orange)
![UI](https://img.shields.io/badge/UI-QtQuick%202.0%20%2F%20UiKit%201.0-41cd52)
![Nactopus](https://img.shields.io/badge/Nactopus-v1%20ready-purple)

</div>

---

**DOOM on NAC** (`doom-psa-nac`) integrates [`doomgeneric`](https://github.com/ozkl/doomgeneric) directly into the Peugeot / PSA NAC infotainment unit (i.MX6 ARMv7, Linux 3.10) under **Applications → Vehicle Apps → DOOM** (or **Connectivity**)—with zero custom Qt plugins, no SDL windowing, and no persistent flash writes during gameplay.

<p align="center">
  <img src="assets/gameplay.png" alt="DOOM running on PSA NAC" width="85%" />
</p>
<p align="center">
  <img src="assets/menu-tile.png" alt="DOOM tile in Applications › Vehicle Apps" width="85%" />
</p>

> **Bench Prototype Notice:** Vehicle operation and reverse-camera priority remain unverified. Use an isolated bench or emulator.

## Architecture

Game logic runs in an isolated static ARMv7 C process, double-buffering `320×200` BMP frames in `tmpfs` (`/tmp/nac-doom`) while QtQuick renders them on demand.

```mermaid
flowchart LR
    subgraph NAC UI["QtQuick 2.0 / UiKit 1.0"]
        QML["Vehicle Apps → DOOM\n(bind-mounted QML)"]
    end

    subgraph TMPFS["/tmp/nac-doom (tmpfs)"]
        BMP["frame0.bmp / frame1.bmp\n+ atomic state.json"]
        IPC["keys · cmd · req"]
    end

    subgraph ENGINE["Native ARMv7 Engine"]
        DOOM["nac-doom-armv7\n(doomgeneric, static musl)"]
        SUP["Supervisor\n(/opt/nac-doom/system/is-parked)"]
        JS["/dev/input/js0\n(USB Gamepad)"]
    end

    QML -- "reads current frame" --> BMP
    QML -- "touch bits & requests" --> IPC
    DOOM -- "writes alternating BMPs" --> BMP
    IPC --> DOOM
    IPC --> SUP
    JS --> DOOM
```

## Features

- **Native Vehicle Apps Integration** — The default bind-mount overlay shows **Vehicle Apps** even on cars calibrated to show only **Connectivity**. It adds a **DOOM** tile whose QML view loads on demand and is released on close.
- **Zero-Plugin, Flash-Safe Rendering** — Alternates two `320×200` BMP buffers in `tmpfs` and publishes the active frame atomically via `state.json`.
- **Touch & USB Gamepad Support** — Play with on-screen touch controls or plug in a standard Linux USB joystick (`/dev/input/js0`).
- **Static ARMv7 Cross-Build** — Single self-contained binary compiled with `zig cc -target arm-linux-musleabihf -mcpu=cortex_a9 -static`.
- **Standalone or Nactopus v1** — Deploy manually via `system/install.sh` or package as a Nactopus v1 tarball.

## Quick Start

**Prerequisites:** Bash, Python 3, Git, [Zig](https://ziglang.org/), your matching stock QML directory, and an authorized IWAD placed at `wad/doom1.wad` or `wad/freedoom1.wad`.

```sh
# 1. Fetch doomgeneric sources
bash tools/fetch_sources.sh

# 2. Cross-compile the static ARMv7 binary
bash tools/build.sh nac

# 3. Generate icons and patched Applications page (verifies stock hash)
#    Pass `connectivity` as the 3rd arg to place DOOM in Connectivity instead.
python3 tools/make_icons.py icons
python3 tools/make_pages.py /path/to/stock pages            # Vehicle Apps tab
# python3 tools/make_pages.py /path/to/stock pages connectivity  # Connectivity tab

# 4. Run project verification suite
python3 tests/verify_project.py
```

### Standalone Bench Install

Transfer `dist/bin/nac-doom-armv7`, `system/`, `pages/`, `icons/`, `qml/`, and `wad/` to the bench target (preserving directory structure), provide a trusted executable at `/opt/nac-doom/system/is-parked`, and run as `root`:

```sh
sh system/install.sh && reboot
```

## Using the Real DOOM WAD

The engine (`doomgeneric`) **is** the real DOOM engine—only the game data file (`.wad`) differs. Because id Software's commercial WADs are copyrighted, this repo cannot bundle them and references **Freedoom** (`freedoom1.wad`) only as a free drop-in placeholder.

To play the **real DOOM** instead, copy your own WAD into `/opt/nac-doom/wad/` (no rebuild needed):

- **Official Shareware (Episode 1, free):** place `doom1.wad` at `/opt/nac-doom/wad/doom1.wad`.
- **Full DOOM / DOOM II (if you own it):** copy your `doom.wad` (or `doom2.wad`) as `/opt/nac-doom/wad/doom1.wad` and remove `freedoom1.wad` if present.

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

## Safety & Reversibility

- **Parking Interlock (Default: Required):** The supervisor blocks launch and halts gameplay unless `/opt/nac-doom/system/is-parked` exits `0` for fresh, confirmed parked state. No vehicle signal adapter is included—keep this interlock enabled.
- **Screen-Hide Pause:** When the host emits its screen-hiding signal (e.g. reverse camera takeover), QML releases touch input and pauses the engine, resuming when shown again. This is not a direct reverse-gear sensor; verify on a bench.
- **Fully Reversible:** Stock pages are never overwritten on disk—only overlaid via bind mount. To completely remove a standalone install, run `sh system/uninstall.sh` as `root` and reboot. *(Note: uninstall removes installed IWAD and config copies; keep originals backed up.)*

## Nactopus v1 Packaging

Use Nactopus separately from standalone installation. Place your trusted parking hook at `system/is-parked` before packing:

```sh
# Optional: override default packer path if needed
export NACTOPUS_PACKER=/path/to/Nactopus/tools/pack_pkg.py

sh nactopus-pkg/pack_for_nactopus.sh
```

This stages an isolated payload, recomputes manifest `sha256` (matching catalog `payload_sha256`), and outputs `dist/nac_doom-1.0.0.tar.gz`.

- **Install:** Install and enable via Nactopus, then reboot. Keep the package directory accessible at boot.
- **Uninstall:** Disable in Nactopus before uninstalling, then reboot to clear cached UI.
- **Note:** The archive bundles any present IWADs and generated firmware pages—keep it private unless redistribution is authorized. Runtime currently reads `nac-doom.conf` (Nactopus UI settings are persisted to `state/settings.json` only).
