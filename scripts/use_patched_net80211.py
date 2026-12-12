"""Link the validated project-local ESP32-C5 Wi-Fi archive."""
Import("env")

import hashlib
from pathlib import Path

archive = Path(env.subst("$PROJECT_DIR")) / "updated-lib" / "libnet80211.a"
data = archive.read_bytes() if archive.is_file() else b""
if not data.startswith(b"!<arch>\n"):
    raise RuntimeError("updated-lib/libnet80211.a is not a linker archive")

# Inspect the first ELF member before adding the archive to the link search path.
offset = 8
machine = None
while offset + 60 <= len(data):
    header = data[offset:offset + 60]
    if header[58:60] != b"`\n":
        raise RuntimeError("updated-lib/libnet80211.a has an invalid member header")
    size = int(header[48:58].strip())
    member = data[offset + 60:offset + 60 + size]
    if len(member) != size:
        raise RuntimeError("updated-lib/libnet80211.a is truncated")
    if member.startswith(b"\x7fELF"):
        machine = int.from_bytes(member[18:20], "little")
        break
    offset += 60 + size + (size & 1)
if machine != 243:  # ELF EM_RISCV; ESP32-C5 is RISC-V.
    raise RuntimeError("updated-lib/libnet80211.a is not built for ESP32-C5")

env.Prepend(LIBPATH=[str(archive.parent)])
env.Replace(PIG_NET80211_SHA256=hashlib.sha256(data).hexdigest())
print("FIGlicious C5 net80211: " + str(archive))
