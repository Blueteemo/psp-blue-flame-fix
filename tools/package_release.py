#!/usr/bin/env python3
"""Package a local release from a tag and verified PRXs."""
import argparse
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import subprocess
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

ROOT = Path(__file__).resolve().parent.parent
PATHS = {
    "cxmb.prx": "SEPLUGINS/cxmb/cxmb.prx",
    "blue-flame-timing.prx": "SEPLUGINS/blue-flame-timing.prx",
    "blue-flame-row-compatible.prx": "SEPLUGINS/blue-flame-row-compatible.prx",
    "blue-flame-iso-transition.prx": "SEPLUGINS/blue-flame-iso-transition.prx",
}
INSTALL_FILES = (
    "README.md", "README.zh-CN.md", "LICENSE", "NOTICE", "manifest.json",
    "config/PLUGINS.example.TXT", "config/PLUGINS.iso-transition.TXT", "config/conf.example.txt",
    "docs/build.md", "docs/build.zh-CN.md", "docs/release-notes.md",
    "tools/build_rcomage.py", "tools/rcomage-rlz.patch", "tools/RCOMage-COPYING", "tools/patch_theme.py",
    "tools/iso_transition.py",
)


def git(*args):
    return subprocess.check_output(["git", "-C", ROOT, *args])


def sha(data):
    return sha256(data).hexdigest()


def package(tag, plugins, output):
    revision = git("rev-parse", "--verify", f"refs/tags/{tag}^{{commit}}").decode().strip()
    git("diff", "--quiet", revision, "--")
    if git("status", "--porcelain"):
        raise ValueError("The repository has changes outside the release tag.")
    manifest = json.loads(git("show", f"{revision}:manifest.json"))
    if tag != "v" + manifest["version"]:
        raise ValueError("Tag and manifest version differ.")
    assets = {}
    for name, destination in PATHS.items():
        binary = (plugins / name).read_bytes()
        if sha(binary) != manifest["plugins"][name]:
            raise ValueError(f"Unexpected plugin SHA-256: {name}")
        assets[destination] = binary

    name = "psp-blue-flame-fix-" + tag
    source_zip = git("archive", "--format=zip", f"--prefix={name}/", revision)
    with ZipFile(BytesIO(source_zip)) as source:
        if source.testzip() is not None:
            raise ValueError("Source ZIP failed CRC verification.")
        for path in INSTALL_FILES:
            assets[path] = source.read(f"{name}/{path}")
    install = BytesIO()
    with ZipFile(install, "w", compression=ZIP_DEFLATED) as z:
        for path, data in sorted(assets.items()):
            entry = ZipInfo(f"{name}/{path}")
            entry.external_attr = 0o100644 << 16
            z.writestr(entry, data, compress_type=ZIP_DEFLATED)
    with ZipFile(install) as z:
        if z.testzip() is not None or any(z.read(f"{name}/{p}") != data for p, data in assets.items()):
            raise ValueError("Install ZIP failed readback verification.")

    output.mkdir(parents=True, exist_ok=False)
    files = {f"{name}-install.zip": install.getvalue(), f"{name}-source.zip": source_zip}
    for path, data in files.items():
        (output / path).write_bytes(data)
    (output / "release-notes.md").write_bytes(assets["docs/release-notes.md"])
    sums = "".join(f"{sha(data)}  {path}\n" for path, data in files.items())
    (output / "SHA256SUMS").write_text(sums, encoding="ascii")
    print(f"Release {tag} -> {revision}\n{sums}", end="")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tag")
    parser.add_argument("--plugins", type=Path, default=ROOT / "build/plugins")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    package(args.tag, args.plugins, args.output)
