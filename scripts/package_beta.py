"""Package only a successful firmware build, using the builder's flash offsets."""
Import("env")

import hashlib
import json
from pathlib import Path
import shutil
import tempfile


def package(source, target, env):
    # cyd28-2usb is an upload alias for cyd28. Its separate build directory
    # produces a different ELF, so it must not replace the canonical package.
    if env.subst("$PIOENV") == "cyd28-2usb":
        return
    root = Path(env.subst("$PROJECT_DIR"))
    version = env["PIG_BETA_VERSION"]
    profiles = {
        "wardriver": ("XiaoC5", "4Fig", "4 Fig", "seeed-xiao-esp32-c5", "esp32c5", 8),
        "onefig": ("XiaoC5", "OneFig", "One Fig", "seeed-xiao-esp32-c5", "esp32c5", 8),
        "cyd28": ("CYD28", "2USB", "2.8 Fig (two USB)", "figlicious-esp32-cyd28", "esp32", 4),
        "nm-c5-cyd": ("NM-CYD-C5", "2.8Fig", "NM-CYD-C5", "figlicious-esp32c5-nm-cyd", "esp32c5", 16),
    }
    family, directory, edition, board, chip, flash_mb = profiles[env.subst("$PIOENV")]
    framework_lib = Path(env.PioPlatform().get_package_dir("framework-arduinoespressif32-libs")) / chip / "lib/libnet80211.a"
    wifi_lib = root / "updated-lib/libnet80211.a" if chip == "esp32c5" else framework_lib
    wifi_library = "project-local ESP32-C5" if chip == "esp32c5" else "installed framework"
    if not wifi_lib.is_file():
        raise RuntimeError(str(wifi_lib) + " is missing")
    wifi_lib_bytes = wifi_lib.read_bytes()
    if not wifi_lib_bytes.startswith(b"!<arch>\n"):
        raise RuntimeError(str(wifi_lib) + " is not a linker archive")
    wifi_lib_sha256 = hashlib.sha256(wifi_lib_bytes).hexdigest()
    if chip == "esp32c5" and wifi_lib_sha256 != env.get("PIG_NET80211_SHA256"):
        raise RuntimeError("The linked ESP32-C5 Wi-Fi archive changed during the build")
    output = root / "builds" / family / version / directory
    output.parent.mkdir(parents=True, exist_ok=True)
    prefix = "figlicious-" + directory + "-" + version + "-" + family
    images = [(int(str(offset), 0), Path(env.subst(str(path))))
              for offset, path in env.get("FLASH_EXTRA_IMAGES", [])]
    images.append((int(env.subst("$ESP32_APP_OFFSET"), 0), Path(str(target[0]))))
    images.sort()
    if not images or len(images) < 3:
        raise RuntimeError("Builder did not supply a complete flash image set")
    artifacts = []
    end = 0
    merged = bytearray()
    with tempfile.TemporaryDirectory(prefix=".beta-", dir=output.parent) as temporary:
        staging = Path(temporary)
        for offset, path in images:
            data = path.read_bytes()
            if not data or offset < end or offset + len(data) > flash_mb * 1024 * 1024:
                raise RuntimeError("Empty, overlapping or oversized flash image: " + str(path))
            merged.extend(b"\xff" * (offset - end))
            merged.extend(data)
            end = offset + len(data)
            name = prefix + "-" + path.name
            (staging / name).write_bytes(data)
            artifacts.append({"file": name, "offset": hex(offset), "bytes": len(data),
                              "sha256": hashlib.sha256(data).hexdigest()})
        merged_name = prefix + "-merged.bin"
        (staging / merged_name).write_bytes(merged)
        # A merged image is flashed at zero; check that every input survived intact.
        for item in artifacts:
            offset = int(item["offset"], 0)
            if merged[offset:offset + item["bytes"]] != (staging / item["file"]).read_bytes():
                raise RuntimeError("Merged image differs from component " + item["file"])
        artifacts.append({"file": merged_name, "offset": "0x0", "bytes": len(merged),
                          "sha256": hashlib.sha256(merged).hexdigest()})
        packages = {}
        elf = Path(env.subst("$BUILD_DIR/${PROGNAME}.elf"))
        elf_name = prefix + "-firmware.elf"
        shutil.copy2(elf, staging / elf_name)
        diagnostic = {"file": elf_name, "bytes": elf.stat().st_size,
                      "sha256": hashlib.sha256(elf.read_bytes()).hexdigest()}
        toolchain = "toolchain-xtensa-esp-elf" if chip == "esp32" else "toolchain-riscv32-esp"
        for name in ("framework-arduinoespressif32", "framework-arduinoespressif32-libs", toolchain, "tool-esptoolpy"):
            directory = env.PioPlatform().get_package_dir(name)
            if directory:
                info = json.loads((Path(directory) / "package.json").read_text())
                packages[name] = info.get("version", "unknown")
        manifest = {"product": "FIGlicious", "edition": edition, "version": version, "board": board,
                    "profile": "audit-beta", "flash_size": str(flash_mb) + "MB", "source_sha256": env["PIG_SOURCE_SHA256"],
                    "platform": json.loads((Path(env.PioPlatform().get_dir()) / "platform.json").read_text())["version"], "packages": packages, "artifacts": artifacts,
                    "hardware_tested": False, "wifi_library": wifi_library,
                    "wifi_library_sha256": wifi_lib_sha256, "diagnostic_elf": diagnostic}
        manifest_text = json.dumps(manifest, indent=2) + "\n"
        if (output / "manifest.json").exists() and (output / "manifest.json").read_text() != manifest_text:
            raise RuntimeError("Packaged inputs or binaries changed; increment VERSION instead of replacing this beta")
        (staging / "manifest.json").write_text(manifest_text)
        (staging / "SHA256SUMS").write_text("".join(item["sha256"] + "  " + item["file"] + "\n" for item in artifacts + [diagnostic]))
        instructions = "FIGlicious " + version + " / " + edition + " / " + board + " / audit beta\n\n"
        instructions += "Use either the merged image at 0x0 OR the individual images at the offsets below.\n"
        instructions += "Do not flash both sets. Flashing the merged image overwrites settings in its address range.\n"
        instructions += "No device was flashed or hardware-tested when producing this package.\n\n"
        instructions += "\n".join(item["offset"] + "  " + item["file"] for item in artifacts) + "\n"
        (staging / "FLASHING.txt").write_text(instructions)
        if not output.exists():
            staging.rename(output)
        else:
            for path in staging.iterdir():
                if not (output / path.name).exists():
                    shutil.copy2(path, output / path.name)
    print("Packaged " + str(output))


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", package)
