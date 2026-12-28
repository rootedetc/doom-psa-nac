"""Offline checks for the NAC port and Nactopus package."""
import json
import os
from pathlib import Path
import re
import runpy
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PKG = ROOT / "nactopus-pkg/nac_doom"
packer = runpy.run_path(os.getenv("NACTOPUS_PACKER", "/Users/marko/Documents/Nactopus/tools/pack_pkg.py"))
m = json.loads((PKG / "manifest.json").read_text())
packer["validate_manifest"](m, PKG)
assert m["sha256"] == packer["compute_payload_sha256"](PKG)
assert m["id"] == "nac_doom" and m["version"] == "1.0.0" and m["category"] == "app"
assert m["firmware"] == ["44.07.33.32"] and m["hardware"] == m["conflicts"] == []
assert m["requires_reboot"] is True
controls = {c["key"]: c for c in m["settings_schema"]}
assert {k: c["type"] for k, c in controls.items()} == dict(
    parked_only="toggle", sound_enabled="toggle", usb_gamepad="toggle", wad_file="select")
assert controls["parked_only"]["default"] is True
assert controls["wad_file"]["options"] == ["auto", "doom1.wad", "freedoom1.wad"]
print("Manifest and template payload OK")

qml = (ROOT / "qml/DoomApp.qml").read_text()
c = (ROOT / "src/doomgeneric_nac.c").read_text()
qml = re.sub(r'''//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*' ''',
             "", qml, flags=re.S | re.X)
depth = 0
for char in qml:
    depth += (char == "{") - (char == "}")
    assert depth >= 0, "unexpected closing QML brace"
assert depth == 0, "unclosed QML brace"


def masks(pattern, source):
    pairs = re.findall(pattern, source, re.M)
    result = {key.lower().replace("_", ""): int(bit) for key, bit in pairs}
    assert len(pairs) == len(result) == len(set(result.values())) == 14, pairs
    return result


front = masks(r"property\s+int\s+btn(\w+):\s*1\s*<<\s*(\d+)", qml)
back = masks(r"^\s*BTN_(\w+)\s*=\s*\(1u?\s*<<\s*(\d+)\)", c)
assert front == back, (front, back)
print("QML braces and 14 input bits OK")

for folder in ("tools", "nactopus-pkg"):
    for path in sorted((ROOT / folder).rglob("*.sh")):
        check = subprocess.run(["sh", "-n", path], capture_output=True)
        if b"bash" in path.read_bytes().splitlines()[0]:
            # On Linux /bin/sh can be dash, which cannot parse Bash arrays.
            subprocess.run(["bash", "-n", path], check=True)
            if check.returncode:
                print(f"{path.name} requires Bash, sh -n rejected Bash syntax")
        else:
            check.check_returncode()
print("Shell syntax checked")

with tempfile.TemporaryDirectory() as tmp:
    pkg = Path(tmp) / "pkg"
    shutil.copytree(PKG, pkg)
    (pkg / "payload/bin").mkdir()
    (pkg / "payload/bin/nac-doom").write_bytes(b"fixture")
    shutil.copytree(ROOT / "qml", pkg / "payload/qml")
    # Redirect the deployment link into the disposable fixture.
    shutil.copytree(ROOT / "system", pkg / "payload/system")
    units = Path(tmp) / "units"
    mock = Path(tmp) / "systemctl"
    mock.write_text("#!/bin/sh\nexit 1\n")
    mock.chmod(0o755)
    link = Path(tmp) / "nac-doom"
    for hook_path in pkg.glob("*.sh"):
        hook_path.write_text(hook_path.read_text()
                             .replace("app=/opt/nac-doom", 'app="$TEST_LINK"')
                             .replace("units=/etc/systemd/system", 'units="$TEST_UNITS"'))
    config = Path(tmp) / "config.json"
    data = json.dumps({k: v["default"] for k, v in controls.items()})
    config.write_text(data)
    config.chmod(0o444)
    state = pkg / "state"
    for hook in ("install", "apply", "enable", "apply", "disable", "uninstall"):
        for _ in range(2):
            subprocess.run(["sh", hook + ".sh"], cwd=pkg, check=True,
                           env=dict(os.environ, NACTOPUS_CONFIG=str(config), TEST_LINK=str(link),
                                    TEST_UNITS=str(units), PATH=tmp + os.pathsep + os.environ["PATH"]))
        if hook == "install": assert os.access(pkg / "payload/bin/nac-doom", os.X_OK)
        if hook == "apply" and (state / "requested").exists():
            assert link.resolve() == (pkg / "payload").resolve()
            assert (state / "enabled").exists()
            assert (state / "settings.json").read_text() == data
        elif hook == "disable":
            assert (state / "settings.json").read_text() == data
        if hook != "apply" or not (state / "requested").exists():
            assert not link.is_symlink()
            assert not (state / "enabled").exists()
    assert not any(p.is_symlink() for p in units.rglob("*"))
    assert not state.exists() and config.read_text() == data
print("Repeated lifecycle hooks OK")

# Exercise the real packer without requiring an ARM compiler or stock firmware.
import hashlib
import tarfile

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    for folder in ("nactopus-pkg", "qml", "system"):
        shutil.copytree(ROOT / folder, root / folder)
    (root / "tools").mkdir()
    shutil.copy(ROOT / "tools/make_icons.py", root / "tools")
    for name in ("dist/bin/nac-doom-armv7", "pages/pages.txt", "pages/INTERNET_0006SkinLogic.qml"):
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(b"fixture")
    result = subprocess.check_output(["sh", "nactopus-pkg/pack_for_nactopus.sh"], cwd=root,
                                     env=dict(os.environ, NAC_DOOM_PAGES="pages"))
    with tarfile.open(root / "dist/nac_doom-1.0.0.tar.gz") as archive:
        manifest = json.load(archive.extractfile("manifest.json"))
        digest = hashlib.sha256()
        for item in sorted(archive.getmembers(), key=lambda entry: entry.name):
            if item.isfile() and item.name.startswith("payload/"):
                sha = hashlib.sha256(archive.extractfile(item).read()).hexdigest()
                digest.update(f"{sha}  {item.name}\n".encode())
        assert digest.hexdigest() == manifest["sha256"] == json.loads(result)["payload_sha256"]
        assert archive.getmember("payload/bin/nac-doom").size > 0
print("Fixture archive and independently computed payload digest OK")
