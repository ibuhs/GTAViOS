#!/usr/bin/env python3
"""Corrects one instruction in the generated C++. Run after every `rexglue codegen`.

vexptefp is 2 to the power x, four floats at a time. The console returns 0 for a result too small
for a float and infinity for one too large. ReXGlue 0.13.1 builds the exponent bits without a limit,
so anything below -127 wraps around to an enormous number: 2^-140 comes out near 2^116. GTA V turns
decibels into volumes with it, and a sound muffled to nothing by walls played at full volume.

This limits x to -127..128, where the same arithmetic gives exactly 0 and infinity. A value that is
not a number stays one, as on the console.
"""

import argparse
import re
from pathlib import Path

BLOCK = re.compile(
    r"(// vexptefp(?:128)? [^\n]*\n(?:[^\n]*\n){1,2}?\t+simde__m128 x = )"
    r"simde_mm_load_ps\((ctx\.v\d+\.f32)\);"
)
LIMITED = (
    r"\1simde_mm_max_ps(simde_mm_set1_ps(-127.0f), "
    r"simde_mm_min_ps(simde_mm_set1_ps(128.0f), simde_mm_load_ps(\2)));"
)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("generated", nargs="?", default="local/generated/default", type=Path)
    generated = parser.parse_args().generated
    fixed = done = total = 0
    for path in sorted(generated.glob("*.cpp")):
        text = path.read_text()
        uses = text.count("// vexptefp")
        if not uses:
            continue
        total += uses
        new, count = BLOCK.subn(LIMITED, text)
        fixed += count
        done += text.count("simde_mm_max_ps(simde_mm_set1_ps(-127.0f), simde_mm_min_ps(simde_mm_set1_ps(128.0f)")
        if count:
            path.write_text(new)
    if not total or fixed + done != total:
        parser.exit(1, f"FAIL: {total} uses of vexptefp in {generated}, {fixed} fixed, {done} fixed before\n")
    print(f"PASS: {total} uses of vexptefp, {fixed} fixed now, {done} before")


if __name__ == "__main__":
    main()
