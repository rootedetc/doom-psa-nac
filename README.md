# NAC DOOM

Bench prototype for the Peugeot 208 II NAC Wave 3 running Wave 4 firmware **44.07.33.32** (i.MX6 ARMv7, Linux 3.10, QtQuick 2.0 and UiKit 1.0). Vehicle operation and camera priority remain unverified. Use an isolated bench or emulator.

## How it works

The generated Vehicle Apps page adds **Applications → Vehicle Apps → DOOM**. A bind mount presents the modified page over the matching stock page until unmounted. The loader creates the QML view on demand and releases it on close.

doomgeneric keeps game logic in a separate process. The C backend alternates two 320×200 BMPs in tmpfs under `/tmp/nac-doom` and atomically publishes the current buffer and frame number in `state.json`. This lets QtQuick read one frame while the engine writes the next without an SDL window, custom Qt plugin or persistent frame writes. QML sends touch bits through `keys`, engine commands through `cmd` and supervisor requests through `req`.

- **Touch** uses the left direction pad and right fire, use, weapon and enter buttons.
- **USB** uses Linux `/dev/input/js0`. Axes 0/1 steer and move. Buttons 0–3 use, fire, run and cycle weapons. Buttons 4/5 strafe, 6 opens the map and 7 sends Escape.
- **Parking** defaults to required. The supervisor blocks launch and stops play unless a trusted executable at `/opt/nac-doom/system/is-parked` returns success for fresh, confirmed parked data. No vehicle signal adapter is supplied. Keep the interlock enabled.
- **Reverse camera** depends on the host emitting its screen-hiding signal. QML releases touch input and requests pause on hide, then requests resume on show. This is not a direct reverse-gear sensor. Verify screen takeover and pause on a bench before relying on them.

## Build and verify

Use Bash, Python 3, Git and Zig. The NAC build invokes `zig cc -target arm-linux-musleabihf -mcpu=cortex_a9 -static`. Supply your own matching stock QML directory and authorized IWAD in `wad/doom1.wad` or `wad/freedoom1.wad`.

```sh
bash tools/fetch_sources.sh
bash tools/build.sh nac
python3 tools/make_icons.py icons
python3 tools/make_pages.py /path/to/stock pages
python3 tests/verify_project.py
```

The page generator checks the stock hash. Keep the output separate from the originals. The verifier and packaging helper use `/Users/marko/Documents/Nactopus/tools/pack_pkg.py` by default. Set `NACTOPUS_PACKER` to its absolute path elsewhere. Verification uses a disposable binary and page fixture for the archive test.

## Standalone installation

Transfer `dist/bin/nac-doom-armv7`, `system/`, `pages/`, `icons/`, `qml/` and `wad/` together, preserving paths. From the staged root on the bench target, run `sh system/install.sh` as root. Provide the trusted executable parking hook at the installed path above and reboot. To remove, run `sh system/uninstall.sh` from the staged tree as root and reboot. Removal deletes installed IWAD and configuration copies. Keep originals elsewhere.

## Nactopus v1

Use this route separately from standalone installation. Include the trusted parking executable as `system/is-parked` before packing. Run `sh nactopus-pkg/pack_for_nactopus.sh` after the build and page generation. The helper stages an isolated payload and writes `dist/nac_doom-1.0.0.tar.gz`. The packer recomputes manifest `sha256` and prints the same digest as catalog `payload_sha256`. The archive contains any supported IWADs present and the generated firmware page. Keep it private unless redistribution is authorized.

Install and enable through the manager, then reboot. The package directory must remain accessible at boot. Hooks link the payload and systemd services, copy validated JSON to package-local `state/settings.json` and remove owned links on disable. Disable before uninstalling and reboot to clear cached UI. The runtime currently reads `nac-doom.conf`, not the saved JSON. The four settings are stored only. Parking defaults on, sound is unavailable, the gamepad is polled automatically and the supervisor prefers doom1 over freedoom1.
