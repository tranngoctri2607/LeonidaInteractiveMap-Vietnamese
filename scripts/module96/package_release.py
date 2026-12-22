#!/usr/bin/env python3
"""Assemble the approved Module 9.6 Native-only release from the full source.
No compilation, downloads, game access, or payload creation. Python is dev-only.
"""
from pathlib import Path
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED
import argparse
import hashlib
import json
import os
import tempfile

ROOT = Path(__file__).resolve().parents[2]
TEMPLATE = ROOT / "release96"
TOP = "LeonidaNativeMap-v1.0.2-VI-All-in-One"
MANIFEST_PIN = "b05e5f6dd771342240e759a1b32de76ff6af63011e47f6db85d9d3197f1c6d27"
INVENTORY_PIN = "c3dc6a4a9f2babdab6ac07ea58d4c802af1e1abea758e42c897eb8df0eb9ad1a"

def sha(data):
    return hashlib.sha256(data).hexdigest()

def load(base, rel):
    path = base
    for part in Path(rel).parts:
        if part in ("..", ".") or part.startswith(("/", "\\")):
            raise ValueError(rel)
        path = path / part
        if path.is_symlink():
            raise ValueError(f"Linked package input: {path}")
    if not path.is_file():
        raise FileNotFoundError(path)
    return path.read_bytes()

def package(output):
    if output.exists():
        raise FileExistsError(f"Refusing to replace: {output}")
    output.parent.mkdir(parents=True, exist_ok=True)
    files = {}
    def add(base, rel):
        if rel in files:
            raise ValueError(f"Duplicate entry: {rel}")
        files[rel] = load(base, rel)

    for rel in (
        "INSTALL.bat", "PREVIEW.bat", "ROLLBACK.bat",
        "README-INSTALL-VI.txt", "CREDITS-VI.txt", "release-manifest.json",
        "payload/LeonidaNativeMap.asi", "payload/native-ctest.xml",
        "payload/build-receipt.json",
    ):
        add(TEMPLATE, rel)

    for rel in (
        "LICENSE",
        "installer/Release-Menu.ps1",
        "installer/InstallerTransaction.psm1",
        "installer/PayloadBuilder.psm1",
        "installer/InstallerPlanner.psm1",
        "installer/DependencyManager.psm1",
        "installer/manifest.json",
        "installer/vicehook-known-releases.json",
        "installer/install-plan-manifest.json",
        "installer/install-plan-manifest-v0142-legacy.json",
        "assets/data/calibration.json",
        "assets/data/gamersky.json",
        "assets/data/mapgenie.json",
        "assets/data/native_vi.json",
        "assets/icons/gamersky_atlas.png",
        "assets/icons/mapgenie_atlas.png",
        "third_party/vicehook/ViceHook.dll",
        "third_party/vicehook/LICENSE",
        "third_party/vicehook/NOTICE.md",
        "third_party/vicehook/vicehook-bundle.json",
        "third_party/vicehook/vicehook-bundle.json.sha256",
    ):
        add(ROOT, rel)

    if sha(files["release-manifest.json"]) != MANIFEST_PIN:
        raise ValueError("Release manifest not approved")
    m = json.loads(files["release-manifest.json"])
    for name, pin in m["payload"].items():
        actual = files["payload/" + name]
        if sha(actual) != pin["sha256"] or len(actual) != pin["size"]:
            raise ValueError(f"Unapproved payload: {name}")
    receipt = json.loads(files["payload/build-receipt.json"])
    if (
        receipt["source_fingerprint"] != m["native_source_fingerprint"]
        or receipt["asi_sha256"] != m["payload"]["LeonidaNativeMap.asi"]["sha256"]
        or receipt["ctest_report_sha256"] != m["payload"]["native-ctest.xml"]["sha256"]
        or not receipt["ctest_passed"] or receipt["ctest_count"] != 13
    ):
        raise ValueError("Receipt does not match approved release")
    paths = ["CMakeLists.txt"] + sorted(
        p.relative_to(ROOT).as_posix() for p in (ROOT/"native-overlay").rglob("*")
        if p.is_file()
    )
    # Names do not differ only by case; reproduce the source build fingerprint's
    # case-insensitive sort and LF-separated ASCII paths.
    fingerprint = sha("\n".join(
        f"{path}:{sha(load(ROOT,path))}" for path in sorted(paths, key=str.casefold)
    ).encode("utf-8"))
    if fingerprint != m["native_source_fingerprint"]:
        raise ValueError(f"Native source fingerprint changed: {fingerprint}")
    if sha(files["installer/install-plan-manifest.json"]) != INVENTORY_PIN:
        raise ValueError("Unapproved Native install inventory")
    if sha(files["installer/install-plan-manifest-v0142-legacy.json"]) != "237ffbe5e4b520380dfc0e4cd3d120d61cfadee8a1f214f7643de93147f28a5e":
        raise ValueError("Legacy rollback inventory mismatch")
    inv = json.loads(files["installer/install-plan-manifest.json"])
    for entry in inv["files"]:
        b = files[entry["source"]]
        if sha(b) != entry["sha256"] or len(b) != entry["size"]:
            raise ValueError(f"Unapproved inventory file: {entry['source']}")
    dep = json.loads(files["installer/manifest.json"])["dependency"]
    for pinned in [dep["bundle_evidence"], dep["binary"], dep["known_releases"], *dep["licenses"]]:
        if sha(files[pinned["path"]]) != pinned["sha256"]:
            raise ValueError(f"Dependency integrity error: {pinned['path']}")
    if sha(files["third_party/vicehook/ViceHook.dll"]) != m["dependency"]["sha256"]:
        raise ValueError("Wrong bundled ViceHook")
    files["SHA256SUMS.txt"] = "".join(
        f"{sha(data)}  {rel}\n" for rel, data in sorted(files.items())
    ).encode("utf-8")
    # Deterministic relative paths and ordering, no ASI except the approved
    # payload, and no development or standalone map files.
    fd, tmp_name = tempfile.mkstemp(dir=output.parent, suffix=".tmp")
    os.close(fd)
    tmp = Path(tmp_name)
    try:
        with ZipFile(tmp, "w", compression=ZIP_DEFLATED, compresslevel=6) as z:
            for rel, data in sorted(files.items()):
                info = ZipInfo(f"{TOP}/{rel}", (2026, 12, 21, 0, 0, 0))
                info.compress_type = ZIP_DEFLATED
                info.external_attr = 0o644 << 16
                z.writestr(info, data, compress_type=ZIP_DEFLATED, compresslevel=6)
        with ZipFile(tmp) as z:
            if z.testzip() is not None or set(z.namelist()) != {f"{TOP}/{r}" for r in files}:
                raise ValueError("ZIP integrity or allowlist failed")
            for rel, data in files.items():
                if z.read(f"{TOP}/{rel}") != data:
                    raise ValueError(f"ZIP byte mismatch: {rel}")
        # Exclusive final creation: never overwrite an existing release.
        with output.open("xb") as out:
            out.write(tmp.read_bytes())
    finally:
        tmp.unlink(missing_ok=True)
    print(f"Release ZIP: {output}")
    print(f"Files: {len(files)} | SHA256: {sha(output.read_bytes())}")

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, default=ROOT/(TOP+".zip"))
    args = parser.parse_args()
    package(args.output.resolve())
