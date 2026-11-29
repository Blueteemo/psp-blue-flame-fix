#!/usr/bin/env python3
"""Build an RLZ-capable RCOMage locally from two pinned upstream checkouts."""
import argparse
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

RCOMAGE = "54ca649a9a6aba150a1fbe423f4c3aec611ee913"
PSPDECRYPT = "c156627db7634d395c380c0a9589130f603307fc"


def export_tree(source, revision, destination):
    destination.mkdir()
    archive = subprocess.check_output(["git", "-C", source, "archive", revision])
    subprocess.run(["tar", "-xf", "-", "-C", destination], input=archive, check=True)


def build(source, decrypt, output):
    patch = Path(__file__).resolve().with_name("rcomage-rlz.patch")
    output.mkdir(parents=True, exist_ok=False)
    with TemporaryDirectory(prefix="blue-flame-rcomage-") as scratch:
        temp = Path(scratch)
        rcomage, pspdecrypt = temp / "rcomage", temp / "pspdecrypt"
        export_tree(source, RCOMAGE, rcomage)
        export_tree(decrypt, PSPDECRYPT, pspdecrypt)
        subprocess.run(["git", "apply", patch], cwd=rcomage, check=True)
        data = output / "data"
        shutil.copytree(rcomage / "data", data)
        if sys.platform == "darwin":
            sdk = subprocess.check_output(["xcrun", "--show-sdk-path"], text=True).strip()
            xml_flags = [f"-I{sdk}/usr/include/libxml2"]
            iconv = ["-liconv"]
        else:
            xml_flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "libxml-2.0"], text=True))
            iconv = []
        cc, cxx = (shlex.split(os.environ.get(k, default)) for k, default in (("CC", "cc"), ("CXX", "c++")))
        flags = ["-O2", f"-I{rcomage}", f"-I{rcomage / 'src'}", f"-I{pspdecrypt}",
                 f'-DDATADIR="{data}"', *xml_flags]
        sources = [*sorted((rcomage / "src").glob("*.c")), *sorted((rcomage / "7z").glob("*.cc")),
                   pspdecrypt / "libLZR.c"]
        objects = []
        for source in sources:
            obj = temp / (source.stem + ".o")
            compiler = cxx if source.suffix == ".cc" else cc
            compat = [] if source.suffix == ".cc" else [
                "-Wno-error=implicit-function-declaration", "-Wno-error=incompatible-pointer-types"]
            subprocess.run([*compiler, *flags, *compat, "-c", source, "-o", obj], check=True)
            objects.append(obj)
        subprocess.run([*cxx, *objects, "-lxml2", "-lz", *iconv, "-o", output / "rcomage"], check=True)
    print(output / "rcomage")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rcomage_checkout", type=Path)
    parser.add_argument("pspdecrypt_checkout", type=Path)
    parser.add_argument("output_dir", type=Path)
    args = parser.parse_args()
    build(args.rcomage_checkout.resolve(), args.pspdecrypt_checkout.resolve(), args.output_dir.resolve())
