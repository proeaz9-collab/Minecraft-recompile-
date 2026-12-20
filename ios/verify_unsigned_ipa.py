"""Verify the project's unsigned iPhoneOS package without Xcode or extraction."""
import argparse
import hashlib
import json
import plistlib
import re
import stat
import struct
import zipfile
from pathlib import Path

from scanout_assets import MANIFEST, identity, read_guest
from verify_frame_timing_report import TIMING_BUNDLE, TIMING_MANIFEST, check_identity

PAYLOAD = "Payload/"
APP = PAYLOAD + "HomebrewAOT.app/"
EXECUTABLE = "HomebrewAOT"
IOS_PLATFORM = 2
LC_BUILD_VERSION = 0x32
LC_CODE_SIGNATURE = 0x1D
LC_MAIN = 0x80000028
MAX_MEMBER = 64 * 1024 * 1024
TIMING_MESH = "cell-valley.mesh"
TIMING_METAL = "RSXScene.metallib"


def read_small(archive, path, limit=128 * 1024):
    entry = archive.getinfo(path)
    if entry.is_dir() or entry.file_size > limit:
        raise ValueError(f"invalid bundled metadata: {path}")
    return archive.read(entry)


def inspect_image(stream, length):
    header = stream.read(32)
    if len(header) != 32:
        raise ValueError("truncated Mach-O header")
    magic, cpu, _, kind, count, size, _, _ = struct.unpack("<8I", header)
    if (magic, cpu, kind) != (0xFEEDFACF, 0x0100000C, 2):
        raise ValueError("expected a thin ARM64 Mach-O executable")
    if not 0 < count <= 2048 or not 0 < size <= min(length - 32, 1024 * 1024):
        raise ValueError("invalid Mach-O command table")
    commands = stream.read(size)
    if len(commands) != size:
        raise ValueError("truncated Mach-O command table")

    pos, minimum, entryoff = 0, None, None
    for _ in range(count):
        if pos + 8 > size:
            raise ValueError("truncated Mach-O command")
        command, width = struct.unpack_from("<2I", commands, pos)
        if width < 8 or width % 8 or pos + width > size:
            raise ValueError("invalid Mach-O command length")
        if command == LC_CODE_SIGNATURE:
            raise ValueError("Mach-O contains a code signature command")
        if command == LC_BUILD_VERSION:
            if width < 24 or minimum is not None:
                raise ValueError("invalid or duplicate build version")
            platform, minimum, _, tools = struct.unpack_from("<4I", commands, pos + 8)
            if platform != IOS_PLATFORM or width != 24 + tools * 8:
                raise ValueError("Mach-O build platform must be iPhoneOS (not Simulator)")
        if command == LC_MAIN:
            if width != 24 or entryoff is not None:
                raise ValueError("invalid or duplicate executable entry point")
            entryoff, _ = struct.unpack_from("<2Q", commands, pos + 8)
        pos += width
    if pos != size or not minimum or entryoff is None or not 32 + size <= entryoff < length:
        raise ValueError("missing build version or valid entry point")
    return minimum >> 16, (minimum >> 8) & 255, minimum & 255


def verify(ipa, scanout_elf=None, *, timing_identity=None):
    if scanout_elf is not None and timing_identity is not None:
        raise ValueError("verify only one original guest profile at a time")
    with zipfile.ZipFile(ipa) as archive:
        entries = archive.infolist()
        if not entries or len(entries) > 128 or sum(e.file_size for e in entries) > 2 * MAX_MEMBER:
            raise ValueError("unexpected IPA size or entry count")
        seen, normalized = set(), set()
        for entry in entries:
            name = entry.filename
            path = name.rstrip("/")
            parts = path.split("/")
            kind = stat.S_IFMT(entry.external_attr >> 16)
            if (path in normalized or any(part in ("", ".", "..") for part in parts) or "\\" in name
                or (name != PAYLOAD and not name.startswith(APP))
                or entry.flag_bits & 1 or entry.file_size > MAX_MEMBER
                or (entry.create_system == 3 and kind not in (0, stat.S_IFREG, stat.S_IFDIR))):
                raise ValueError(f"unexpected archive entry: {name!r}")
            if "_CodeSignature" in parts or "embedded.mobileprovision" in parts:
                raise ValueError("IPA contains signing or provisioning material")
            seen.add(name)
            normalized.add(path)

        info = plistlib.loads(read_small(archive, APP + "Info.plist"))
        if not isinstance(info, dict) or (
            info.get("CFBundlePackageType"), info.get("CFBundleExecutable"),
            info.get("CFBundleSupportedPlatforms"), info.get("LSRequiresIPhoneOS")
        ) != ("APPL", EXECUTABLE, ["iPhoneOS"], True):
            raise ValueError("Info.plist does not describe the iPhoneOS app")
        identifier = info.get("CFBundleIdentifier")
        if not isinstance(identifier, str) or not re.fullmatch(r"dev\.homebrew\.ppuaot(?:\.[a-z0-9]+)?", identifier):
            raise ValueError("unexpected homebrew bundle identifier")
        binary = archive.getinfo(APP + EXECUTABLE)
        if binary.create_system == 3 and not (binary.external_attr >> 16) & 0o111:
            raise ValueError("main binary is not executable")
        with archive.open(binary) as executable:
            minimum = inspect_image(executable, binary.file_size)
        short = ".".join(map(str, minimum[:2]))
        full = ".".join(map(str, minimum))
        if info.get("MinimumOSVersion") not in ({full, short} if minimum[2] == 0 else {full}):
            raise ValueError("Info.plist minimum iOS version differs from Mach-O")

        scanout = None
        if scanout_elf is not None:
            allowed = {PAYLOAD, APP, APP + EXECUTABLE, APP + "Info.plist",
                       APP + "build-info.json", APP + MANIFEST}
            if seen - allowed:
                raise ValueError("scanout IPA contains unexpected resources or a raw guest binary")
            scanout = identity(read_guest(scanout_elf))
            if json.loads(read_small(archive, APP + MANIFEST)) != scanout:
                raise ValueError("packaged scanout manifest does not match the original ELF")
        elif APP + MANIFEST in seen:
            raise ValueError("scanout IPA requires --scanout-elf to verify the build identity")

        if timing_identity is not None:
            required = {APP + name for name in (TIMING_MANIFEST, TIMING_MESH, TIMING_METAL)}
            allowed = required | {PAYLOAD, APP, APP + EXECUTABLE, APP + "Info.plist",
                                  APP + "build-info.json"}
            if not required <= seen or seen - allowed:
                raise ValueError("timing IPA has missing or unexpected scene resources")
            if identifier != TIMING_BUNDLE or info.get("UIFileSharingEnabled") is not True:
                raise ValueError("timing IPA needs its separate bundle ID and Documents file sharing")
            expected = json.loads(timing_identity.read_text())
            check_identity(expected)
            if json.loads(read_small(archive, APP + TIMING_MANIFEST)) != expected:
                raise ValueError("packaged timing identity does not match the expected scene")
            mesh_hash = hashlib.sha256()
            with archive.open(APP + TIMING_MESH) as mesh:
                for block in iter(lambda: mesh.read(128 * 1024), b""):
                    mesh_hash.update(block)
            if mesh_hash.hexdigest() != expected["mesh_sha256"]:
                raise ValueError("packaged timing mesh does not match the scene identity")
            if not archive.getinfo(APP + TIMING_METAL).file_size:
                raise ValueError("empty timing Metal library")
        elif APP + TIMING_MANIFEST in seen or identifier == TIMING_BUNDLE:
            raise ValueError("timing IPA requires --timing-identity to verify the build identity")

        damaged = archive.testzip()
        if damaged:
            raise ValueError(f"IPA CRC failed: {damaged}")
    report = {"bundle": identifier, "platform": "iPhoneOS", "architecture": "arm64",
              "minimum_ios": short if minimum[2] == 0 else full, "unsigned": True,
              "scanout": scanout}
    if timing_identity is not None:
        report["timing_identity"] = expected
    return report


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("ipa", type=Path)
    profile = p.add_mutually_exclusive_group()
    profile.add_argument("--scanout-elf", type=Path)
    profile.add_argument("--timing-identity", type=Path,
                         help="manifest from a known original timing build")
    a = p.parse_args()
    try:
        print(json.dumps(verify(a.ipa, a.scanout_elf, timing_identity=a.timing_identity), sort_keys=True))
    except (KeyError, OSError, ValueError, RuntimeError, zipfile.BadZipFile, plistlib.InvalidFileException) as exc:
        p.exit(2, f"Unsigned IPA verification: {exc}\n")


if __name__ == "__main__":
    main()
