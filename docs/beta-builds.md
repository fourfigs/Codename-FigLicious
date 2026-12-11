# XIAO C5 beta packages

`VERSION` is the single version source. Use `MAJOR.MINOR.PATCH-beta.N`, beginning with `0.1.0-beta.1`. Increase the beta number whenever build sources change after a successful package. The build refuses a lower packaged version or changed source content under an existing version. It also refuses to replace an existing package with different binaries or tool versions.

Run `pio run -e wardriver` from the project root. The version appears at startup, on the display loading screen, in `/api/state`, and in the web footer. The build generates `include/version.h`; do not edit it directly.

Successful builds create `builds/XiaoC5/<version>/` with versioned component BIN files and a merged BIN. The manifest records SHA-256 checksums, source fingerprint, package versions, flash offsets, and the build profile. The merge places each original component at its builder-supplied offset with erased-flash padding and verifies every component byte. Flash the merged image at `0x0`, or the separate components at the offsets in `FLASHING.txt`. No device is flashed automatically.

The 4 Fig audit beta includes passive discovery, received-packet logging, manual recovery watches, and a bounded reconnect action from the native target monitor. The default 4 Fig configuration selects `updated-lib/libnet80211.a`; local configuration may instead use a patched framework library. Earlier `release/` binaries are not this beta.

A successful compile and merge do not verify display wiring, touch, SD, GPS, radio behavior, or recovery on physical hardware.

The `onefig` environment builds the compact XIAO ESP32-C5 OLED/button profile;
`cyd28` builds for the single-USB ESP32-2432S028R 2.8-inch display. Run
`pio run -e onefig -e cyd28` to build both. These environments leave the
firmware and component images in their respective `.pio/build/` directories
and do not overwrite existing beta packages. Neither target has been
hardware-tested.

`pio run -e cyd28-2usb` builds the separate two-USB CYD profile. It assumes
an ST7789 display; an absent SD card or GPS receiver is supported. It does
not package or overwrite existing beta images, and requires hardware testing.
