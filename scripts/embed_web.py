"""Embed the local, dependency-free dashboard in ESP32 program flash."""
from pathlib import Path
import base64

try:
    Import("env")
    root = Path(env.subst("$PROJECT_DIR"))
except NameError:
    root = Path(__file__).resolve().parents[1]
html = (root / "web" / "index.html").read_text()
logo = base64.b64encode((root / "web" / "figlicious-logo-128.png").read_bytes()).decode("ascii")
html = html.replace('src="figlicious-logo-128.png"', 'src="data:image/png;base64,' + logo + '"')
output = '#pragma once\n#include <Arduino.h>\nstatic const char kPigWebHtml[] PROGMEM = R"PIGWEB(' + html + ')PIGWEB";\n'
target = root / "include" / "pig_web_asset.h"
if not target.exists() or target.read_text() != output:
    target.write_text(output)
