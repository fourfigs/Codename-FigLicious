# XIAO C5 beta packages

`VERSION` is the single version source and uses `MAJOR.MINOR.PATCH-beta.N`. The current implementation is `0.1.0-beta.3`; the beta number changed because package policy refuses to reuse an already packaged version after build inputs change.

Build both hardware editions from the project root:

```sh
pio run -e wardriver -e little_pig
```

`wardriver` remains the Big Pig environment. `little_pig` selects the fixed Little Pig OLED/button/piezo profile. The build generates `include/version.h`; do not edit it directly.

Successful builds create edition-specific packages:

```text
builds/XiaoC5/<version>/BigPig/
builds/XiaoC5/<version>/LittlePig/
```

Every directory contains versioned component BIN files, a merged BIN, `FLASHING.txt`, `SHA256SUMS` and `manifest.json`. The manifest identifies the environment/hardware edition, source fingerprint, linked `updated-lib/libnet80211.a` fingerprint, package versions, flash offsets and hardware-validation status. Flash the merged image at `0x0`, or the separate components at the documented offsets, never both sets.

Discovery uses active Wi-Fi probes and active BLE scan requests. Hidden-network resolution also retains received beacon, probe-response, association and reassociation evidence. Active PMKID/handshake association attempts require lab confirmation, a selected visible WPA-family AP or a hidden AP. Writable SD storage is needed if you wish to save, else you just see live results. They use an intentionally invalid test key, deauthentication frames, disconnect the dashboard during the test, and write captured evidence plus `/reconnect-tests.csv`.

A successful compile, merge and checksum verification do not validate display wiring, button timing on physical hardware, SD electrical compatibility, GPS reception, piezo rating, radio discovery, PMKID/EAPOL behavior or recovery on a physical device.
