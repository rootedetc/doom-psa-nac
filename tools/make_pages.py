#!/usr/bin/env python3
"""make_pages.py STOCK-FOLDER OUT-FOLDER [vehicle|connectivity] — generate the 44.07.33.32 Applications overlay."""
import difflib
import hashlib
import sys
from pathlib import Path


def add(text, anchor, new, after=True):
    if text.count(anchor) != 1:
        raise SystemExit(f'anchor not found exactly once, nothing written: {anchor.strip()[:60]!r}')
    return text.replace(anchor, anchor+new if after else new+anchor)


LAST_TILE = {
    'vehicle': '''                                    onClicked: {
                                        InternetApi.requestVehicleScreen(InternetApiTypes.PanelLaunch_EcoCoaching)
                                    }
                                }
''',
    'connectivity': '''                                    onClicked: InternetApi.requestBaiduScreen()
                                }
''',
}

def applications(text, tile='vehicle'):
    if tile == 'vehicle':
        text = add(text, '''    property bool myAppsTabVisibility: (InternetApi.features.tripComputer.available ||
''', '''                                        true || // Keep Vehicle Apps available for DOOM.
''')
    text = add(text, LAST_TILE[tile], '''
                                // DOOM 1 of 2: own tile
                                TwoToneButton {
                                    directSource: "file:///opt/nac-doom/icons/doom"
                                    text: "DOOM"
                                    onClicked: doomLoader.active = true
                                }
''')
    return add(text, '''    }

    onTabStateChanged: helper.selectActiveTab()''', '''
        // DOOM 2 of 2: own pages, loaded on tap, unloaded on close, asleep while another screen is shown
        Loader {
            id: doomLoader
            anchors.fill: parent
            active: false
            source: "file:///opt/nac-doom/qml/DoomApp.qml"
            onStatusChanged: if (status === Loader.Error) {
                active = false
            }
        }
        Connections {
            target: doomLoader.item
            ignoreUnknownSignals: true
            onCloseRequested: doomLoader.active = false
        }
        Connections {
            target: screenManager
            ignoreUnknownSignals: true
            onSgnShowing: if (doomLoader.item) doomLoader.item.shown = true
            onSgnHiding: if (doomLoader.item) doomLoader.item.shown = false
        }
''', after=False)


PAGES = (('0a06510926c00a3d4c36e57f58a03e47', 'Conn/Internet/qml/InternetHMILib/INTERNET_0006SkinLogic.qml', applications,
          'InternetApplication', 'ovip-sys-conn-internet-app'),
)


def make(old, tile='vehicle'):
    if tile not in LAST_TILE:
        raise SystemExit(f'tile={tile}: must be vehicle or connectivity, nothing written')
    made, lines, said = {}, [], []
    for md5, place, change, program, unit in PAGES:
        name = place.rsplit('/', 1)[1]
        if hashlib.md5(old[name]).hexdigest() != md5:
            raise SystemExit(f'{name}: not the file of firmware 44.07.33.32, nothing written')
        end = '\r\n' if b'\r\n' in old[name] else '\n'
        text = old[name].decode('utf-8').replace('\r\n', '\n')
        new = change(text, tile)
        diff = [x for x in difflib.unified_diff(text.splitlines(), new.splitlines(), lineterm='', n=0) if x[:3] not in ('+++', '---')]
        gone = sum(x[0] == '-' for x in diff)
        if gone:
            raise SystemExit(f'{name}: {gone} lines would be removed, nothing written')
        made[name] = new.replace('\n', end).encode('utf-8')
        lines.append(f'{md5} {hashlib.md5(made[name]).hexdigest()} {place} {name} {program} {unit}\n')
        said.append(f"{name}: {sum(x[0] == '+' for x in diff)} lines added, 0 removed")
    return made, ''.join(lines), said


if __name__ == '__main__':
    stock, out = Path(sys.argv[1]), Path(sys.argv[2])
    tile = sys.argv[3] if len(sys.argv) > 3 else 'vehicle'
    old = {}
    for _, place, *_ in PAGES:
        name = place.rsplit('/', 1)[1]
        old[name] = (stock/name if (stock/name).exists() else stock/place).read_bytes()
    if (out/name).resolve() in {(stock/name).resolve(), (stock/place).resolve()}:
        raise SystemExit("use a separate output directory")
    made, listing, said = make(old, tile)
    out.mkdir(parents=True, exist_ok=True)
    for name, data in made.items():
        (out/name).write_bytes(data)
    (out/'pages.txt').write_bytes(listing.encode('ascii'))
    print('\n'.join(said))
