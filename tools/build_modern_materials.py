"""Build the three opt-in flight materials from the user's retail DATA and editable recipes.

Run with Python, NumPy and Pillow. Runtime maps are DDS with complete mip chains.
"""
import argparse
import io
import json
from pathlib import Path
import struct

import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "DATA_EXTRA/MATERIALS/modern"
RECIPES = OUT / "recipes.json"
WEIGHTS = np.array((0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64))


def read_atlas(path, texture):
    archive = path.read_bytes()
    magic, version, nodes, node_bytes, _, stride, strings, _, _, data = struct.unpack_from("<10I", archive)
    if magic != 0x20465455 or version != 0x101 or stride != 44:
        raise ValueError(f"Unsupported UTF archive: {path}")
    def node(offset):
        if offset % stride or not 0 <= offset < node_bytes:
            raise ValueError(f"Invalid UTF node in {path}")
        peer, key, flags, _, child, _, _, size = struct.unpack_from("<8I", archive, nodes + offset)
        name = archive[strings + key:archive.index(0, strings + key)].decode("ascii")
        return peer, name, flags, child, size

    def lookup(start, wanted):
        visited = set()
        offset = start
        while offset not in visited:
            visited.add(offset)
            peer, name, flags, child, size = node(offset)
            if name.lower() == wanted.lower():
                return flags, child, size
            if not peer:
                break
            offset = peer
        raise ValueError(f"{wanted} not found in {path}")

    _, root, _ = lookup(0, "\\")
    _, library, _ = lookup(root, "texture library")
    _, texture_node, _ = lookup(library, texture)
    _, start, size = lookup(texture_node, "MIPS")
    return Image.open(io.BytesIO(archive[data + start:data + start + size])).convert("RGBA")


def bc7_block(block):
    # BC7 mode 6 represents two RGBA endpoints and one interpolant per texel.
    pixels = block.reshape(16, 4).astype(np.int32)
    center = pixels - pixels.mean(axis=0)
    axis = np.linalg.eigh(center.T @ center)[1][:, -1]
    projection = pixels @ axis
    endpoints = pixels[[projection.argmin(), projection.argmax()]]
    pbits = []
    values = []
    opaque = np.all(pixels[:, 3] == 255)
    for endpoint in endpoints:
        choices = [np.clip(np.rint((endpoint - bit) / 2), 0, 127).astype(np.int32) for bit in (0, 1)]
        bit = 1 if opaque else min((0, 1), key=lambda n: np.sum((2 * choices[n] + n - endpoint) ** 2))
        pbits.append(bit)
        values.append(choices[bit])
    a, b = (2 * values[i] + pbits[i] for i in (0, 1))
    palette = ((64 - WEIGHTS[:, None]) * a + WEIGHTS[:, None] * b + 32) // 64
    indices = (((pixels[:, None, :] - palette) ** 2).sum(axis=2)).argmin(axis=1)
    if indices[0] >= 8:
        values.reverse()
        pbits.reverse()
        indices = 15 - indices
    bits, position = 64, 7
    fields = [(x, 7) for pair in zip(*values) for x in pair]
    fields += [(x, 1) for x in pbits] + [(indices[0], 3)] + [(x, 4) for x in indices[1:]]
    for value, width in fields:
        bits |= int(value) << position
        position += width
    assert position == 128
    return bits.to_bytes(16, "little")


def write_dds(path, image, kind):
    base_w, base_h = image.size
    mip_data = []
    while True:
        w, h = image.size
        padded = np.pad(np.asarray(image), ((0, -h % 4), (0, -w % 4), (0, 0)), mode="edge")
        if kind == "normal":
            buffer = io.BytesIO()
            Image.fromarray(padded).save(buffer, format="DDS", pixel_format="BC5")
            mip = buffer.getvalue()[148:]
        else:
            mip = b"".join(bc7_block(padded[y:y+4, x:x+4])
                           for y in range(0, padded.shape[0], 4)
                           for x in range(0, padded.shape[1], 4))
        assert len(mip) == ((w + 3) // 4) * ((h + 3) // 4) * 16
        mip_data.append(mip)
        if image.size == (1, 1):
            break
        image = image.resize((max(1, w // 2), max(1, h // 2)), Image.Resampling.BOX)
    fourcc = int.from_bytes(b"DX10", "little")
    header = struct.pack("<31I", 124, 0xa1007, base_h, base_w, len(mip_data[0]), 0, len(mip_data),
                         *([0] * 11), 32, 4, fourcc, 0, 0, 0, 0, 0, 0x401008, 0, 0, 0, 0)
    dxgi = {"base": 99, "normal": 83, "surface": 98, "emissive": 99}[kind]
    path.write_bytes(b"DDS " + header + struct.pack("<5I", dxgi, 3, 0, 1, 0) + b"".join(mip_data))


def author(atlas, recipe):
    source = np.asarray(atlas, dtype=np.float32) / 255
    rgb = source[:, :, :3]
    luminance = rgb @ np.array([0.2126, 0.7152, 0.0722])
    coarse = np.asarray(atlas.convert("L").filter(ImageFilter.GaussianBlur(2)), dtype=np.float32) / 255
    detail = luminance - coarse
    saturation = rgb.max(axis=2) - rgb.min(axis=2)
    signal = np.array(recipe["signal"]) / 255
    panels = np.clip((coarse - 0.14) * 5, 0, 1)
    markings = np.clip(saturation * 3.2, 0, 1)
    # Retain the retail color, including panel markings and the blue tint.
    color = rgb
    bright = np.clip((luminance - 0.68) * 2.8, 0, 1) * markings
    height = np.tanh(detail * 8) + panels * 0.1
    nx = (np.roll(height, 1, 1) - np.roll(height, -1, 1)) * 0.28
    ny = (np.roll(height, 1, 0) - np.roll(height, -1, 0)) * 0.28
    normal = np.stack((nx, ny, np.ones_like(nx)), axis=2)
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)
    metalness = np.clip(recipe["metalness"] * (1 - markings * 0.55), 0, 1)
    roughness = np.clip(recipe["roughness"] + np.abs(detail) * 0.3 + markings * 0.12, 0, 1)
    one = np.ones_like(nx)
    maps = {
        "base": np.dstack((color, source[:, :, 3])),
        "normal": normal * 0.5 + 0.5,
        "surface": np.stack((metalness, roughness, one * 0, one), axis=2),
        "emissive": np.dstack((bright[:, :, None] * signal, one)),
    }
    return {key: Image.fromarray(np.rint(np.clip(value, 0, 1) * 255).astype(np.uint8))
            for key, value in maps.items()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("retail_data", type=Path)
    parser.add_argument("--working", type=Path, help="Optional location for editable PNG map exports")
    args = parser.parse_args()
    for material in json.loads(RECIPES.read_text(encoding="utf-8")):
        atlas = read_atlas(args.retail_data / material["library"], material["texture"])
        directory = OUT / material["id"]
        directory.mkdir(exist_ok=True)
        for kind, image in author(atlas, material).items():
            if args.working:
                destination = args.working / material["id"]
                destination.mkdir(parents=True, exist_ok=True)
                image.save(destination / f"{kind}.png")
            path = directory / f"{kind}.dds"
            write_dds(path, image, kind)
            print(path.relative_to(ROOT), path.stat().st_size, flush=True)


if __name__ == "__main__":
    main()
