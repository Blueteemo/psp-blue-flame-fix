"""Build the optional ISO launch page from the user's Blue Flame gameboot."""
from copy import deepcopy
from hashlib import sha256
from pathlib import Path
from struct import pack, unpack_from
from subprocess import run
from xml.etree import ElementTree as ET

OPENING = b"/vsh/resource/opening_plugin.rco"
GAMEBOOT = b"/vsh/resource/gameboot.pmf"
SCREEN = (480, 272)
LOGO = (112, 103, 368, 167)


def last_frame(pmf, ffmpeg, work):
    # A PSMF header precedes the MPEG program stream.
    if len(pmf) < 16 or pmf[:4] != b"PSMF":
        raise ValueError("The CTF gameboot does not contain a PSMF header.")
    offset, size = unpack_from(">II", pmf, 8)
    if offset < 16 or size == 0 or offset + size > len(pmf):
        raise ValueError("The PSMF video payload is truncated.")
    program = work / "gameboot.mpg"
    program.write_bytes(pmf[offset:offset + size])
    stream = work / "gameboot.h264"
    rgba = work / "gameboot.rgba"
    command = [ffmpeg, "-hide_banner", "-loglevel", "error"]
    # Match the limited-range playback conversion used in the tested XMB route.
    # Rewrite the flag only in this temporary decode, leaving the PMF intact.
    run(command + [
        "-f", "mpeg", "-i", program, "-map", "0:v:0", "-c:v", "copy",
        "-bsf:v", "h264_metadata=video_full_range_flag=0", "-f", "h264", stream,
    ], check=True)
    # The scalar bilinear conversion avoids platform-specific SIMD rounding.
    run(command + [
        "-cpuflags", "0", "-f", "h264", "-i", stream, "-map", "0:v:0",
        "-fps_mode", "passthrough", "-vf", "scale=in_range=tv:out_range=tv:flags=bilinear,format=rgba",
        "-f", "rawvideo", rgba,
    ], check=True)
    frame_size = SCREEN[0] * SCREEN[1] * 4
    size = rgba.stat().st_size
    if size < frame_size or size % frame_size:
        raise ValueError("The decoded gameboot does not contain a complete final frame.")
    with rgba.open("rb") as decoded:
        decoded.seek(-frame_size, 2)
        return decoded.read(frame_size)


def gim_chunk(kind, size, next_offset):
    return pack("<4I", kind, size, next_offset, 0x10)


def gim_pixel_header(pixel_format, pixel_order, width, height, bpp, height_align, data_size, frame_type):
    # GIM data header followed by a one-entry frame index aligned to 0x40.
    return (
        pack("<I8H7I", 0x30, pixel_format, pixel_order, width, height, bpp,
             16, height_align, 2, 0, 0x30, 0x40, 0x40 + data_size,
             0, 0x10000 | frame_type, 0x10003)
        + pack("<4I", 0x40, 0, 0, 0)
    )


def logo_texture(frame):
    from PIL import Image

    logo = Image.frombytes("RGBA", SCREEN, frame).convert("RGB").crop(LOGO)
    indexed = logo.quantize(colors=256, dither=Image.Dither.NONE)
    palette = indexed.getpalette()
    black = indexed.getpixel((0, 0)) * 3
    if max(palette[black:black + 3]) > 4:
        raise ValueError("The final frame does not have the expected black background.")
    palette[black:black + 3] = (0, 0, 0)
    palette += [0] * (768 - len(palette))
    colors = b"".join(bytes([*palette[i:i + 3], 255]) for i in range(0, len(palette), 3))
    width, height = indexed.size
    pixels = indexed.tobytes()
    # The indexed PSP texture uses swizzled tiles of 16 bytes by eight rows.
    tiles = b"".join(
        pixels[y * width + x:y * width + x + 16]
        for row in range(0, height, 8) for x in range(0, width, 16) for y in range(row, row + 8)
    )
    image_size = 0x50 + len(tiles)
    palette_size = 0x50 + len(colors)
    return (
        b"MIG.00.1PSP\0\0\0\0\0"
        + gim_chunk(2, 0x20 + image_size + palette_size, 0x10)
        + gim_chunk(3, 0x10 + image_size + palette_size, 0x10)
        + gim_chunk(4, image_size, image_size)
        + gim_pixel_header(5, 1, width, height, 8, 8, len(tiles), 1)
        + tiles
        + gim_chunk(5, palette_size, palette_size)
        + gim_pixel_header(3, 0, 256, 1, 32, 1, len(colors), 2)
        + colors
    )


def rebuild_rco(original, pmf, rcomage, ffmpeg, work, expected):
    rco = work / "opening-original.rco"
    rco.write_bytes(original)
    assets = work / "opening-assets"
    assets.mkdir()
    xml = work / "opening-original.xml"
    run([rcomage, "dump", rco, xml, "--resdir", assets], check=True)
    tree = ET.parse(xml)
    objects = tree.find(".//ObjectTree")
    images = tree.find(".//ImageTree")
    page = deepcopy(objects.find("Page[@name='page_psgame']"))
    page.set("name", "page_isogame")

    plane = page.find("Plane")
    for channel in ("redScale", "greenScale", "blueScale"):
        plane.set(channel, "0")
    canvas = deepcopy(plane)
    canvas.attrib.update(name="isoboot_canvas", onInit="nothing")
    page.insert(0, canvas)
    logo = deepcopy(plane)
    logo.attrib.update(
        name="isotitle", posY="1", redScale="1", greenScale="1", blueScale="1",
        width="256", height="64", onInit="nothing", image="image:tex_isotitle", unknownInt18="0xffff",
    )
    page.append(logo)
    objects.append(page)

    gim = work / "isoboot-title.gim"
    gim.write_bytes(logo_texture(last_frame(pmf, ffmpeg, work)))
    images.insert(0, ET.Element(
        "Image", name="tex_isotitle", src=str(gim), format="gim", compression="zlib", unknownByte="0",
    ))
    new_xml, output = work / "opening-patched.xml", work / "opening-patched.rco"
    tree.write(new_xml, encoding="iso-8859-1", xml_declaration=True)
    run([rcomage, "compile", new_xml, output, "--pack-hdr", "none", "--zlib-method", "default"], check=True)
    result = output.read_bytes()
    actual = sha256(result).hexdigest()
    if actual != expected:
        raise ValueError(f"The opening resource differs from the verified build ({actual}). Check FFmpeg, Pillow and RCOMage versions.")
    return result
