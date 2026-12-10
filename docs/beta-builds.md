# XIAO C5 beta packages

`VERSION` is the single version source. Use `MAJOR.MINOR.PATCH-beta.N`, beginning with `0.1.0-beta.1`. Increase the beta number whenever build sources change after a successful package. The build refuses a lower packaged version or changed source content under an existing version. It also refuses to replace an existing package with different binaries or tool versions.

Run `pio run -e wardriver` from the project root. The version appears at startup, on the display loading screen, in `/api/state`, and in the web footer. The build generates `include/version.h`; do not edit it directly.

Successful builds create `builds/XiaoC5/<version>/` with versioned component BIN files and a merged BIN. The manifest records SHA-256 checksums, source fingerprint, package versions, flash offsets, and the build profile. The merge places each original component at its builder-supplied offset with erased-flash padding and verifies every component byte. Flash the merged image at `0x0`, or the separate components at the offsets in `FLASHING.txt`. No device is flashed automatically.

This package is a passive beta: scanning, received-packet logging, hidden-name observations, and manual reboot/reconnection watches. Active deauthentication and PMKID-provocation implementations were removed from the packaged source. The supplied patched archive is preserved locally but is not linked or committed with this beta. The standard SDK archive is used. Earlier `release/` binaries are not this beta.

A successful compile and merge do not verify display wiring, touch, SD, GPS, radio behavior, or recovery on physical hardware.
