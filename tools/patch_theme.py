#!/usr/bin/env python3
"""Rebuild Blue Flame using the user's theme and 6.61 firmware resource."""
import argparse
from copy import deepcopy
from hashlib import sha1, sha256
import json
from pathlib import Path
from struct import Struct, pack_into, unpack_from
from subprocess import CalledProcessError, run
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET

ORIGINAL = "0d303c2dc51e33d48f4602d507bdfa9711614de28c5a585c2c172d5c22f9e331"
STOCK = "e1097d45cc44305959cf26a7d732eb674ab0ab4382dab893f5d9b3cc604d31af"
EXPECTED = "33137a97db79219dc7109dbea019c5ae04430d12132fac7268308a0314e14731"
RESOURCE = b"/vsh/resource/sysconf_plugin.rco"
RECORD = Struct("<64sII")
PAGE = "page_powersave_config_backlight_brightness"
ANCHOR = "page_powersave_config_wlan_powersave"
STRINGS = ("msg_brightness_display", "msgshare_info_level1", "msgshare_info_level2", "msgshare_info_level3")


def checked_bytes(path, digest):
    data = path.read_bytes()
    actual = sha256(data).hexdigest()
    if actual != digest:
        raise ValueError(f"{path}: SHA-256 mismatch (expected {digest}, got {actual})")
    return data


def ctf_directory(data):
    magic, _, count, _ = unpack_from("<IIII", data, 0x10)
    end = len(data) - count * RECORD.size
    table = bytearray(data[end:])
    if magic != 0xDEAD0660 or sha1(table).digest()[:4] != data[20:24]:
        raise ValueError("Unexpected CTF header or directory checksum.")
    return end, table


def find_resource(table, name):
    for index, (raw_name, offset, size) in enumerate(RECORD.iter_unpack(table)):
        if raw_name.split(b"\0", 1)[0] == name:
            return index, offset, size
    raise ValueError(f"CTF entry not found: {name.decode()}")


def replace_resource(source, table_start, table, replacement, name=RESOURCE):
    index, offset, size = find_resource(table, name)
    delta = len(replacement) - size
    for i, (_, start, length) in enumerate(RECORD.iter_unpack(bytes(table))):
        updated_start = start + delta if start > offset else start
        updated_size = len(replacement) if i == index else length
        pack_into("<II", table, i * RECORD.size + 64, updated_start, updated_size)
    header = source[:20] + sha1(table).digest()[:4] + source[24:offset]
    return header + replacement + source[offset + size:table_start] + table


def rebuild_rco(rcomage, original, stock, work):
    theme_assets, stock_strings, merged_strings = (work / d for d in ("theme", "stock", "merged"))
    for directory in (theme_assets, stock_strings, merged_strings):
        directory.mkdir()
    original_rco, stock_rco = work / "original.rco", work / "stock.rco"
    original_rco.write_bytes(original)
    stock_rco.write_bytes(stock)
    theme_xml, stock_xml = work / "original.xml", work / "stock.xml"
    run([rcomage, "dump", original_rco, theme_xml, "--resdir", theme_assets], check=True)
    run([rcomage, "dump", stock_rco, stock_xml, "--resdir", stock_strings, "--images", "-"], check=True)
    theme = ET.parse(theme_xml)
    sony = ET.parse(stock_xml)
    objects = theme.find("./MainTree/ObjectTree")
    if objects.find(f"Page[@name='{PAGE}']") is not None:
        raise ValueError("Theme already contains the brightness page.")
    anchor = objects.find(f"Page[@name='{ANCHOR}']")
    page = sony.find(f"./MainTree/ObjectTree/Page[@name='{PAGE}']")
    if anchor is None or page is None:
        raise ValueError("Brightness page or insert location is missing.")
    objects.insert(list(objects).index(anchor) + 1, deepcopy(page))

    for language in theme.findall("./MainTree/TextTree/TextLang"):
        path = Path(language.get("src"))
        translated = ET.parse(theme_assets / path.name)
        stock_lang = ET.parse(stock_strings / path.name)
        for name in STRINGS:
            entry = stock_lang.find(f"Text[@name='{name}']")
            if entry is None or translated.find(f"Text[@name='{name}']") is not None:
                raise ValueError(f"Unexpected string {name} in {path.name}.")
            translated.getroot().append(deepcopy(entry))
        destination = merged_strings / path.name
        translated.write(destination, encoding="utf-8", xml_declaration=True)
        language.set("src", str(destination))

    merged_xml, rebuilt = work / "merged.xml", work / "rebuilt.rco"
    theme.write(merged_xml, encoding="iso-8859-1", xml_declaration=True)
    run([rcomage, "compile", merged_xml, rebuilt, "--pack-hdr", "none", "--zlib-method", "default"], check=True)
    return rebuilt.read_bytes()


def add_iso_transition(baseline, rcomage, ffmpeg, work, expected_rco):
    from iso_transition import GAMEBOOT, OPENING, rebuild_rco

    table_start, table = ctf_directory(baseline)
    _, opening, opening_size = find_resource(table, OPENING)
    _, gameboot, gameboot_size = find_resource(table, GAMEBOOT)
    resource = rebuild_rco(
        baseline[opening:opening + opening_size],
        baseline[gameboot:gameboot + gameboot_size],
        rcomage, ffmpeg, work, expected_rco,
    )
    return replace_resource(baseline, table_start, table, resource, OPENING)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original_ctf", type=Path)
    parser.add_argument("stock_661_sysconf_rco", type=Path)
    parser.add_argument("output_ctf", type=Path)
    parser.add_argument("--rcomage", type=Path, required=True, help="RCOMage with the RLZ reader built for this project")
    parser.add_argument("--iso-transition", action="store_true", help="Include the optional ISO launch transition")
    parser.add_argument("--ffmpeg", help="FFmpeg executable for --iso-transition (defaults to imageio-ffmpeg)")
    args = parser.parse_args()
    if args.ffmpeg and not args.iso_transition:
        parser.error("--ffmpeg requires --iso-transition.")
    try:
        if args.output_ctf.exists():
            raise ValueError(f"Output already exists: {args.output_ctf}")
        source = checked_bytes(args.original_ctf, ORIGINAL)
        stock = checked_bytes(args.stock_661_sysconf_rco, STOCK)
        table_start, table = ctf_directory(source)
        _, position, size = find_resource(table, RESOURCE)
        rcomage = args.rcomage.resolve()
        with TemporaryDirectory(prefix="blue-flame-theme-") as temporary:
            work = Path(temporary)
            resource = rebuild_rco(rcomage, source[position:position + size], stock, work)
            rebuilt = replace_resource(source, table_start, table, resource)
            actual = sha256(rebuilt).hexdigest()
            if actual != EXPECTED:
                raise ValueError(f"Brightness rebuild differs from the tested CTF ({actual}).")
            if args.iso_transition:
                ffmpeg = args.ffmpeg
                if ffmpeg is None:
                    from imageio_ffmpeg import get_ffmpeg_exe

                    ffmpeg = get_ffmpeg_exe()
                manifest = json.loads((Path(__file__).resolve().parent.parent / "manifest.json").read_text())
                iso = manifest["theme"]["iso_transition"]
                rebuilt = add_iso_transition(rebuilt, rcomage, ffmpeg, work, iso["opening_resource_sha256"])
                actual = sha256(rebuilt).hexdigest()
                if actual != iso["patched_sha256"]:
                    raise ValueError(f"ISO transition rebuild differs from the tested CTF ({actual}).")
        with args.output_ctf.open("xb") as output:
            output.write(rebuilt)
        print(f"{actual}  {args.output_ctf}")
    except (CalledProcessError, OSError, ValueError, ImportError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
