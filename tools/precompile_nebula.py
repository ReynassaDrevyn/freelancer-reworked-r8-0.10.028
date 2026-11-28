"""Build the immutable RP11 volume inputs used by the x64 package."""

import argparse
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
SHADERS = ROOT / "DATA_EXTRA/SHADERS"
NOISE = "noise-v1.bin"
# Order and compile flags match NebulaShaderCachePath and InitializeNebulaShaders.
ENTRIES = (
    ("Fullscreen", "vs_5_0", "nebula_passes.hlsl", ()),
    ("ResolveNearest", "ps_5_0", "nebula_passes.hlsl", ()),
    ("RestoreColor", "ps_5_0", "nebula_passes.hlsl", ()),
    ("PSRaymarch", "ps_5_0", "nebula_volume.hlsl", ("common.hlsli", "nebula_volume.hlsli")),
    ("PSComposite", "ps_5_0", "nebula_composite.hlsl", ("common.hlsli",)),
)


def shader_name(entry, profile, source, includes):
    fingerprint = 1469598103934665603
    data = f"{entry}|{profile}|{4096 if includes else 0}".encode()
    for file in (source, *includes):
        data += b"\0" + (SHADERS / file).read_bytes()
    for byte in data:
        fingerprint = ((fingerprint ^ byte) * 1099511628211) & ((1 << 64) - 1)
    return f"{entry}-{fingerprint:x}.cso"


def package_files(cache):
    yield f"VOLUMETRIC/{NOISE}", cache / NOISE
    for shader in ENTRIES:
        name = shader_name(*shader)
        yield f"SHADERS/nebula/precompiled/{name}", cache / name


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fxc", type=Path, required=True)
    parser.add_argument("--fixture", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    for entry, profile, source, includes in ENTRIES:
        flags = ["/Gec"] if includes else []
        subprocess.run([args.fxc.resolve(), "/nologo", "/E", entry, "/T", profile,
                        *flags, "/Fo", output / shader_name(entry, profile, source, includes),
                        SHADERS / source], check=True)
    noise = output / NOISE
    subprocess.run([args.fixture.resolve(), "--write-nebula-noise", noise], check=True)
    if noise.stat().st_size != 64 ** 3 * 4:
        raise ValueError(f"Invalid generated nebula noise length: {noise}")


if __name__ == "__main__":
    main()
