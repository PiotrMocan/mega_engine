"""Build welded offsets and portrait rig weights for the Studio base library.

The input topology and the compact game templates use the same MakeHuman vertex IDs.
Source assets are CC0. Only compiled differences are distributed with the Studio.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from functools import lru_cache
import gzip
import json
from pathlib import Path
import struct
from urllib.request import urlopen

SOURCE = "https://raw.githubusercontent.com/makehumancommunity/mpfb2/d9648f3257a0b9712281d466245f30d656250154/src/mpfb/data/"
FAMILIES = ("african", "asian", "caucasian")
# Identity sculpt, separately from the artist's adjustable face and build controls.
MODELS = (
    ((0.85, 0.10, 0.05), 0.0, {"head/head-rectangular": 0.39, "nose/nose-flaring-incr": 0.18,
                              "chin/chin-prominent-incr": 0.22, "cheek/l-cheek-bones-incr": 0.18,
                              "cheek/r-cheek-bones-incr": 0.12}),
    ((0.08, 0.86, 0.06), 0.0, {"head/head-oval": 0.36, "chin/chin-width-decr": 0.22,
                              "nose/nose-curve-concave": 0.24, "eyes/l-eye-eyefold-down": 0.23,
                              "eyes/r-eye-eyefold-down": 0.18}),
    ((0.14, 0.14, 0.72), 0.80, {"head/head-square": 0.24, "nose/nose-hump-incr": 0.32,
                                "eyes/l-eye-bag-incr": 0.32, "eyes/r-eye-bag-incr": 0.40,
                                "cheek/l-cheek-volume-decr": 0.16, "cheek/r-cheek-volume-decr": 0.20}),
)


def compile_models(gender, directory, cache):
    def fetch(name):
        path = cache / name
        if not path.is_file():
            path.parent.mkdir(parents=True, exist_ok=True)
            with urlopen(SOURCE + name, timeout=45) as response:
                path.write_bytes(response.read())
        return path.read_bytes()

    @lru_cache(None)
    def target(name):
        rows = gzip.decompress(fetch("targets/" + name + ".target.gz")).splitlines()
        return [(int(s[0]), tuple(map(float, s[1:4]))) for row in rows
                if (s := row.split()) and not s[0].startswith(b"#")]

    base = (directory / f"human_{gender}.vcrcharbase").read_bytes()
    magic, version, sex, count = struct.unpack_from("<8sIII", base)
    assert (magic, version, sex) == (b"VCRCBAS2", 2, int(gender == "male"))
    output = bytearray(struct.pack("<8sIII", b"VCRSHP01", sex, count, len(MODELS)))
    for proportions, age, features in MODELS:
        coefficients = dict(features)
        for family, proportion in zip(FAMILIES, proportions):
            # Subtract the classic template's equal-weight young macro blend.
            coefficients[f"macrodetails/{family}-{gender}-young"] = proportion * (1 - age) - 1 / 3
            if age:
                coefficients[f"macrodetails/{family}-{gender}-old"] = proportion * age
        deltas = [[0.0, 0.0, 0.0] for _ in range(count)]
        with ThreadPoolExecutor(max_workers=4) as pool:
            for weight, rows in zip(coefficients.values(), pool.map(target, coefficients)):
                for vertex, xyz in rows:
                    for axis in range(3):
                        deltas[vertex][axis] += weight * xyz[axis]
        # Source units are decimetres. Signed 16-bit values are in 10 micrometres.
        for delta in deltas:
            output.extend(struct.pack("<3h", *(round(d * 10000) for d in delta)))

    weights = json.loads(fetch("rigs/standard/weights.default.json"))["weights"]
    # Upper/lower eyelids are separate muscles. The game rig merges the second
    # into the first. Cheek raisers similarly share the game mouth-corner bone.
    for group in ("orbicularis04.L", "orbicularis04.R", "risorius03.L", "risorius03.R"):
        entries = [(int(i), round(255 * w)) for i, w in weights[group] if w >= 0.5 / 255]
        output.extend(struct.pack("<I", len(entries)))
        for vertex, weight in entries:
            output.extend(struct.pack("<HB", vertex, weight))
    (directory / f"human_{gender}.vcrshapes").write_bytes(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cache", type=Path, required=True, help="temporary upstream asset directory")
    args = parser.parse_args()
    output_dir = Path(__file__).resolve().parents[1] / "assets" / "character_templates"
    for sex in ("female", "male"):
        compile_models(sex, output_dir, args.cache)
