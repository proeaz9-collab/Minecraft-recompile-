"""Exercise the verifier with explicitly synthetic package structures."""
import hashlib
import json
import plistlib
import stat
import struct
import tempfile
import unittest
import zipfile
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "ios"))
from scanout_assets import ELF_PREFIX, PPC64_EXEC, MANIFEST, identity
from verify_frame_timing_report import TIMING_BUNDLE, TIMING_DOCUMENT_KEYS, TIMING_MANIFEST
from verify_unsigned_ipa import APP, EXECUTABLE, verify


def make_test_image(platform=2, signed=False):
    build = struct.pack("<6I", 0x32, 24, platform, 15 << 16, 18 << 16, 0)
    entry = struct.pack("<2I2Q", 0x80000028, 24, 128, 0)
    signature = struct.pack("<4I", 0x1D, 16, 129, 1) if signed else b""
    commands = build + entry + signature
    header = struct.pack("<8I", 0xFEEDFACF, 0x0100000C, 0, 2, 2 + signed,
                         len(commands), 0, 0)
    return (header + commands).ljust(130, b"\0")


def write_package(path, image=None, suffix=(), **plist_overrides):
    info = plistlib.loads((ROOT / "ios" / "Info.plist").read_bytes())
    info.update(plist_overrides)
    with zipfile.ZipFile(path, "w") as package:
        records = [(APP + "Info.plist", plistlib.dumps(info, fmt=plistlib.FMT_BINARY)),
                   (APP + EXECUTABLE, image if image is not None else make_test_image())]
        for name, data in records + list(suffix):
            item = zipfile.ZipInfo(name)
            item.create_system = 3
            mode = 0o755 if name == APP + EXECUTABLE else 0o644
            item.external_attr = (stat.S_IFREG | mode) << 16
            package.writestr(item, data)


class UnsignedIpaTest(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.ipa = self.root / "synthetic.ipa"

    def test_ios_structure(self):
        write_package(self.ipa)
        report = verify(self.ipa)
        self.assertEqual(report["platform"], "iPhoneOS")
        self.assertEqual(report["architecture"], "arm64")
        self.assertTrue(report["unsigned"])
        self.assertNotIn("timing_files", report)
        info = plistlib.loads((ROOT / "ios" / "Info.plist").read_bytes())
        self.assertTrue(all(key not in info for key in TIMING_DOCUMENT_KEYS))

    def test_simulator_macho_with_device_plist_is_rejected(self):
        write_package(self.ipa, make_test_image(platform=7))
        with self.assertRaisesRegex(ValueError, "not Simulator"):
            verify(self.ipa)

    def test_mismatching_minimum_os_is_rejected(self):
        write_package(self.ipa, MinimumOSVersion="16.0")
        with self.assertRaisesRegex(ValueError, "minimum iOS version"):
            verify(self.ipa)

    def test_signing_is_rejected_in_both_places(self):
        write_package(self.ipa, make_test_image(signed=True))
        with self.assertRaisesRegex(ValueError, "code signature"):
            verify(self.ipa)
        write_package(self.ipa, suffix=[(APP + "_CodeSignature/CodeResources", b"metadata")])
        with self.assertRaisesRegex(ValueError, "signing or provisioning"):
            verify(self.ipa)

    def test_missing_or_wrong_scanout_identity_is_rejected(self):
        guest = self.root / "structural-test.elf"
        source = ELF_PREFIX + bytes(16 - len(ELF_PREFIX)) + PPC64_EXEC + bytes(40)
        guest.write_bytes(source)
        manifest = (APP + MANIFEST, json.dumps(identity(source)).encode())
        write_package(self.ipa, suffix=[manifest])
        self.assertEqual(verify(self.ipa, guest)["scanout"], identity(source))
        with self.assertRaisesRegex(ValueError, "requires --scanout-elf"):
            verify(self.ipa)
        guest.write_bytes(source + b"x")
        with self.assertRaisesRegex(ValueError, "does not match"):
            verify(self.ipa, guest)
        write_package(self.ipa, suffix=[manifest, (APP + "guest.elf", source)])
        with self.assertRaisesRegex(ValueError, "raw guest binary"):
            verify(self.ipa, guest)

    def test_outside_and_ambiguous_paths_are_rejected(self):
        for name in ("extra.txt", APP + "Info.plist/"):
            with self.subTest(name=name):
                write_package(self.ipa, suffix=[(name, b"unexpected entry")])
                with self.assertRaisesRegex(ValueError, "unexpected archive entry"):
                    verify(self.ipa)


class TimingIpaTest(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.ipa = Path(work.name) / "synthetic-timing.ipa"
        self.manifest = Path(work.name) / TIMING_MANIFEST
        mesh = b"synthetic mesh"
        self.expected = {
            "profile": "original-indexed-cell-valley-timing-v1",
            "elf_sha256": "a" * 64,
            "mesh_sha256": hashlib.sha256(mesh).hexdigest(),
            "scalar_runtime_sha256": "b" * 64,
        }
        self.manifest.write_text(json.dumps(self.expected))
        self.resources = {
            TIMING_MANIFEST: self.manifest.read_bytes(),
            "cell-valley.mesh": mesh,
            "RSXScene.metallib": b"synthetic data, not executable GPU code",
        }

    def package(self, image=None, resources=None, omit=(), **overrides):
        plist = {"CFBundleIdentifier": TIMING_BUNDLE, **dict.fromkeys(TIMING_DOCUMENT_KEYS, True)}
        plist.update(overrides)
        for key in omit:
            plist.pop(key)
        write_package(self.ipa, image=image, **plist, suffix=[
            (APP + name, data)
            for name, data in (self.resources if resources is None else resources).items()
        ])

    def audit(self):
        return verify(self.ipa, timing_identity=self.manifest)

    def test_timing_package_needs_explicit_identity_and_matches_it(self):
        self.package()
        with self.assertRaisesRegex(ValueError, "requires --timing-identity"):
            verify(self.ipa)
        report = self.audit()
        self.assertEqual(report["bundle"], TIMING_BUNDLE)
        self.assertEqual(report["platform"], "iPhoneOS")
        self.assertEqual(report["architecture"], "arm64")
        self.assertTrue(report["unsigned"])
        self.assertEqual(report["timing_identity"], self.expected)
        self.assertEqual(report["timing_files"], dict.fromkeys(TIMING_DOCUMENT_KEYS, True))

    def test_rejects_timing_with_wrong_platform_or_signature(self):
        for image, reason in [(make_test_image(platform=7), "not Simulator"),
                              (make_test_image(signed=True), "code signature")]:
            with self.subTest(reason=reason):
                self.package(image=image)
                with self.assertRaisesRegex(ValueError, reason):
                    self.audit()
        self.package(resources={**self.resources, "embedded.mobileprovision": b"fixture"})
        with self.assertRaisesRegex(ValueError, "signing or provisioning"):
            self.audit()

    def test_timing_has_own_bundle_id(self):
        self.package(CFBundleIdentifier="dev.homebrew.ppuaot")
        with self.assertRaisesRegex(ValueError, "separate bundle ID"):
            self.audit()

    def test_timing_rejects_each_missing_files_key(self):
        for key in TIMING_DOCUMENT_KEYS:
            with self.subTest(key=key):
                self.package(omit=(key,))
                with self.assertRaisesRegex(ValueError, key):
                    self.audit()

    def test_timing_requires_boolean_true_files_keys(self):
        for key in TIMING_DOCUMENT_KEYS:
            for value in (False, 1, "YES"):
                with self.subTest(key=key, value=value):
                    self.package(**{key: value})
                    with self.assertRaisesRegex(ValueError, key):
                        self.audit()

    def test_timing_rejects_wrong_expected_manifest_and_substituted_mesh(self):
        self.package()
        self.manifest.write_text(json.dumps({**self.expected, "elf_sha256": "c" * 64}))
        with self.assertRaisesRegex(ValueError, "identity does not match"):
            self.audit()
        self.manifest.write_text(json.dumps({**self.expected, "elf_sha256": "wrong"}))
        with self.assertRaisesRegex(ValueError, "wrong timing profile"):
            self.audit()
        self.manifest.write_text(json.dumps(self.expected))
        self.package(resources={**self.resources, "cell-valley.mesh": b"different mesh"})
        with self.assertRaisesRegex(ValueError, "mesh does not match"):
            self.audit()

    def test_timing_rejects_missing_extra_and_empty_resources(self):
        for resources, reason in [
            ({key: val for key, val in self.resources.items() if key != TIMING_MANIFEST}, "missing"),
            ({**self.resources, "guest.elf": b"fixture"}, "unexpected"),
            ({**self.resources, "RSXScene.metallib": b""}, "empty timing Metal library"),
        ]:
            with self.subTest(reason=reason):
                self.package(resources=resources)
                with self.assertRaisesRegex(ValueError, reason):
                    self.audit()
