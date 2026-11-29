#!/usr/bin/env python3
"""Build the PSP plugins from a clean work directory."""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parent.parent


def run_build(source, output, mac_libs):
    args = ["make", "-j4"]
    if mac_libs:
        assignment = shlex.quote(f"DYLD_LIBRARY_PATH={mac_libs}")
        args += [f"CC=env {assignment} psp-gcc", f"AS=env {assignment} psp-gcc"]
    manifest = json.loads((source / "manifest.json").read_text())
    artifacts = {}
    with TemporaryDirectory(prefix="blue-flame-prx-") as scratch:
        build = Path(scratch)
        for directory in ("cxmb", "plugins"):
            shutil.copytree(source / directory, build / directory,
                            ignore=shutil.ignore_patterns("*.o", "*.elf", "*.prx", "exports.c"))
        cxmb = build / "cxmb/upstream"
        for patch in sorted((build / "cxmb/patches").glob("*.patch")):
            subprocess.run(["git", "apply", patch], cwd=cxmb, check=True)
        for name, path in (
            ("cxmb.prx", cxmb / "cxmb.prx"),
            ("blue-flame-timing.prx", build / "plugins/timing/blue-flame-timing.prx"),
            ("blue-flame-row-compatible.prx", build / "plugins/menu/blue-flame-row-wake.prx"),
            ("blue-flame-iso-transition.prx", build / "plugins/iso-transition/blue-flame-iso-transition.prx"),
        ):
            subprocess.run(args, cwd=path.parent, check=True)
            artifacts[name] = path.read_bytes()
            actual = sha256(artifacts[name]).hexdigest()
            if actual != manifest["plugins"][name]:
                raise ValueError(f"{name}: build SHA-256 differs from the tested binary ({actual})")
        output.mkdir(parents=True, exist_ok=False)
        for name, blob in artifacts.items():
            (output / name).write_bytes(blob)
            print(f"{manifest['plugins'][name]}  {output / name}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / "build/plugins")
    parser.add_argument("--mac-toolchain-libs", type=Path, help="Custom macOS toolchain library directory")
    args = parser.parse_args()
    if not os.environ.get("PSPDEV"):
        parser.error("Set PSPDEV and add its bin directory to PATH.")
    run_build(ROOT, args.output.resolve(), args.mac_toolchain_libs)
