"""Validate the single beta version and prevent reusing it for changed sources."""
Import("env")

import hashlib
import json
from pathlib import Path
import re

root = Path(env.subst("$PROJECT_DIR"))
version = (root / "VERSION").read_text().strip()
pattern = r"(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)-beta\.([1-9]\d*)"
match = re.fullmatch(pattern, version)
if not match:
    raise RuntimeError("VERSION must use MAJOR.MINOR.PATCH-beta.N without leading zeros")
header = '#pragma once\n// Generated from VERSION by scripts/version_beta.py.\n#define PIG_VERSION "' + version + '"\n'
destination = root / "include/version.h"
if not destination.exists() or destination.read_text() != header:
    destination.write_text(header)

files = [root / "VERSION", root / "platformio.ini"]
files.append(root / "updated-lib/libnet80211.a")
for folder in ("src", "include", "scripts", "web"):
    files.extend(p for p in (root / folder).rglob("*") if p.is_file()
                 and "__pycache__" not in p.parts and p.suffix != ".pyc"
                 and p.name not in ("pig_web_asset.h", "pio_wifi_library.py"))
digest = hashlib.sha256()
for path in sorted(files):
    digest.update(path.relative_to(root).as_posix().encode() + b"\0")
    digest.update(hashlib.sha256(path.read_bytes()).digest())
fingerprint = digest.hexdigest()
current = tuple(map(int, match.groups()))
for manifest_path in (root / "builds/XiaoC5").glob("*/manifest.json"):
    manifest = json.loads(manifest_path.read_text())
    previous = re.fullmatch(pattern, manifest["version"])
    if previous and tuple(map(int, previous.groups())) > current:
        raise RuntimeError("VERSION cannot go backwards relative to a packaged beta")
    if manifest["version"] == version and manifest["source_sha256"] != fingerprint:
        raise RuntimeError("Source changed: increment VERSION before packaging another beta")
env.Replace(PIG_BETA_VERSION=version, PIG_SOURCE_SHA256=fingerprint)
print("FIGlicious " + version + " / XiaoC5 / audit beta")
