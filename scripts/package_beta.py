"""Package only a successful firmware build, using the builder's flash offsets."""
Import("env")

import hashlib
import json
from pathlib import Path
import shutil
import tempfile


def package(source, target, env):
    root = Path(env.subst("$PROJECT_DIR"))
    version = env["PIG_BETA_VERSION"]
    pioenv = env.subst("$PIOENV")
    edition = "LittlePig" if pioenv == "little_pig" else "BigPig"
    output = root / "builds/XiaoC5" / version / edition
    output.parent.mkdir(parents=True, exist_ok=True)
    prefix = "PIG-licious-" + edition + "-XIAO-ESP32-C5-" + version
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
            if not data or offset < end or offset + len(data) > 8 * 1024 * 1024:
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
        for name in ("framework-arduinoespressif32", "framework-arduinoespressif32-libs", "toolchain-riscv32-esp", "tool-esptoolpy"):
            directory = env.PioPlatform().get_package_dir(name)
            if directory:
                info = json.loads((Path(directory) / "package.json").read_text())
                packages[name] = info.get("version", "unknown")
        manifest = {"product": "PIG-licious", "version": version, "board": "seeed-xiao-esp32-c5",
                    "hardware": edition, "environment": pioenv, "profile": "active-discovery-beta",
                    "flash_size": "8MB", "source_sha256": env["PIG_SOURCE_SHA256"],
                    "platform": json.loads((Path(env.PioPlatform().get_dir()) / "platform.json").read_text())["version"], "packages": packages, "artifacts": artifacts,
                    "hardware_tested": False, "net80211_sha256": env["PIG_NET80211_SHA256"]}
        manifest_text = json.dumps(manifest, indent=2) + "\n"
        if (output / "manifest.json").exists() and (output / "manifest.json").read_text() != manifest_text:
            raise RuntimeError("Packaged inputs or binaries changed; increment VERSION instead of replacing this beta")
        (staging / "manifest.json").write_text(manifest_text)
        (staging / "SHA256SUMS").write_text("".join(item["sha256"] + "  " + item["file"] + "\n" for item in artifacts))
        instructions = "PIG-licious " + version + " / " + edition + " / Seeed XIAO ESP32-C5\n\n"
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
