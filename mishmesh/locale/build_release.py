#!/usr/bin/env python3
"""Build and verify fixed-language Wio Tracker L1 release packages."""

import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[2]
LANGUAGES = ("en", "de", "fr", "pt", "es")
TRANSPORTS = ("ble", "usb")
APP_START = 0x27000
APP_END = 0xD4000
UF2_FAMILY = 0xADA52840


def version_at(path, name):
    match = re.search(rf'^#define\s+{name}\s+"([^"]+)"', (ROOT / path).read_text(), re.M)
    if not match:
        raise ValueError(f"Missing {name} in {path}")
    return match[1]


def verify(uf2, archive, version):
    with zipfile.ZipFile(archive) as dfu:
        if dfu.testzip():
            raise ValueError(f"Corrupt DFU package {archive}")
        app = dfu.read("firmware.bin")
    if version.encode() + b"\0" not in app:
        raise ValueError(f"{archive} does not contain firmware version {version}")

    raw = uf2.read_bytes()
    block_count, trailing_bytes = divmod(len(raw), 512)
    if not block_count or trailing_bytes:
        raise ValueError(f"{uf2} contains an incomplete UF2 block")

    data = bytearray()
    for i in range(block_count):
        block = raw[i * 512:(i + 1) * 512]
        address = APP_START + i * 256
        expected = (0x0A324655, 0x9E5D5157, 0x2000, address, 256, i, block_count, UF2_FAMILY)
        if (struct.unpack_from("<8I", block) != expected
                or struct.unpack_from("<I", block, 508)[0] != 0x0AB16F30
                or address + 256 > APP_END):
            raise ValueError(f"Unexpected UF2 target or format in block {i} of {uf2}")
        data.extend(block[32:288])
    if not (len(app) <= len(data) < len(app) + 256 and data.startswith(app)):
        raise ValueError(f"{uf2} and {archive} contain different application payloads")
    return len(app)


def package(build, target, output, version, upstream, language):
    filename = f"MishmeshChild-{version}_{target}_{language}_{upstream}"
    uf2 = output / f"{filename}.uf2"
    archive = output / f"{filename}.zip"
    subprocess.run([
        sys.executable, str(ROOT / "bin/uf2conv/uf2conv.py"),
        str(build / target / "firmware.hex"), "-c", "-o", str(uf2), "-f", hex(UF2_FAMILY)
    ], cwd=ROOT, check=True)
    shutil.copyfile(build / target / "firmware.zip", archive)
    used = verify(uf2, archive, version)
    return (uf2, archive), used


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--language", choices=LANGUAGES, action="append",
                        help="Repeat to select languages. Defaults to all five.")
    parser.add_argument("--transport", choices=TRANSPORTS, action="append",
                        help="Repeat to select transports. Defaults to BLE and USB.")
    parser.add_argument("--output", type=Path, help="Package directory")
    args = parser.parse_args()

    version = version_at("mishmesh/ChildVersion.h", "MISHMESH_CHILD_VERSION")
    mishmesh = version_at("mishmesh/Version.h", "MISHMESH_VERSION")
    meshcore = version_at("examples/companion_radio/MyMesh.h", "FIRMWARE_VERSION")
    upstream = f"mm-{mishmesh}_mc-{meshcore}"
    output = (args.output or ROOT / "out" / f"MishmeshChild-{version}-languages").resolve()
    build = ROOT / ".pio/build-child-languages"
    targets = {transport: f"WioTrackerL1_companion_radio_{transport}_mishmesh-child"
               for transport in dict.fromkeys(args.transport or TRANSPORTS)}

    env = os.environ.copy()
    base_flags = env.get("PLATFORMIO_BUILD_FLAGS", "")
    if "MISHMESH_UI_LANGUAGE" in base_flags:
        parser.error("Select the language with --language when using this script.")
    env["PLATFORMIO_BUILD_DIR"] = str(build)

    rows = []
    for language in dict.fromkeys(args.language or LANGUAGES):
        print(f"Building {language.upper()} for {', '.join(targets)}", flush=True)
        env["PLATFORMIO_BUILD_FLAGS"] = f"{base_flags} -DMISHMESH_UI_LANGUAGE={language}".strip()
        command = ["pio", "run"]
        for target in targets.values():
            command.extend(("-e", target))
        subprocess.run(command, cwd=ROOT, env=env, check=True)

        folder = output / language
        folder.mkdir(parents=True, exist_ok=True)
        checksums = []
        for transport, target in targets.items():
            assets, used = package(build, target, folder, version, upstream, language)
            free = APP_END - APP_START - used
            rows.append(f"{language}\t{transport}\t{used}\t{free}")
            for asset in assets:
                checksum = hashlib.sha256(asset.read_bytes()).hexdigest()
                checksums.append(f"{checksum}  {asset.name}\n")
            print(f"{language.upper()} {transport.upper()}: {used:,} bytes used, {free:,} free",
                  flush=True)
        (folder / "SHA256SUMS").write_text("".join(checksums), encoding="utf-8")

    (output / "flash-usage.tsv").write_text(
        "language\ttransport\tused_bytes\tfree_bytes\n" + "\n".join(rows) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
