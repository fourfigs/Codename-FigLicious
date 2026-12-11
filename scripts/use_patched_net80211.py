"""Link the repository-supplied C5 net80211 archive without modifying PlatformIO."""
Import("env")

import hashlib
from pathlib import Path

archive = Path(env.subst("$PROJECT_DIR")) / "updated-lib" / "libnet80211.a"
if not archive.is_file() or archive.stat().st_size < 1024:
    raise RuntimeError("updated-lib/libnet80211.a is missing or invalid")

# -lnet80211 occurs in Espressif's grouped libraries. Putting this directory
# first makes every occurrence resolve to the project-owned archive.
env.Prepend(LIBPATH=[str(archive.parent)])
env.Replace(PIG_NET80211_SHA256=hashlib.sha256(archive.read_bytes()).hexdigest())
print("PIG-licious net80211: " + str(archive))
