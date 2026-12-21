#!/bin/bash
set -euo pipefail
cd /tmp
base64 -di > spinarak.py
mkdir SwitchWake
sed -E 's@"https://github.com/akunilovskii/SwitchWake/releases/download/v[^/]+/SwitchWake.nro"@"/assets/switch/SwitchWake/SwitchWake.nro"@;s@"https://github.com/akunilovskii/SwitchWake/releases/download/v[^/]+/icon.png"@"/assets/icon.png"@' /recipe.json > SwitchWake/pkgbuild.json
# A local asset is looked up relative to the package directory.
sed -i 's|"/assets/|"../../assets/|g' SwitchWake/pkgbuild.json
python3 -B spinarak.py
python3 -B - <<'PY'
from pathlib import Path
import json
p, = json.loads(Path("public/repo.json").read_text())["packages"]
assert p["name"] == "SwitchWake" and p["binary"] == "/switch/SwitchWake/SwitchWake.nro", p
assert Path("SwitchWake/manifest.install").read_text().strip() == "U: switch/SwitchWake/SwitchWake.nro"
assert Path("SwitchWake/switch/SwitchWake/SwitchWake.nro").read_bytes() == Path("/assets/switch/SwitchWake/SwitchWake.nro").read_bytes()
print("Verified the HB App Store package and install manifest.")
PY
