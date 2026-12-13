#!/usr/bin/env python3
"""Copy GTA V's four content packages out of the Install disc image.

The app uses the packages where they are: they belong in its Documents folder, next to the Play
disc's image, under their own names (545408A700000000 to 545408A700000003).
"""

import argparse
import hashlib
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from verify_disc import DiscImage

FOLDER = "content/0000000000000000/545408a7/00000002"
PACKAGES = {
    "545408A700000000": "30bcee7267c401484a5aac58b3b5b8b770f3f647bec6b1fd88debb9639357391",
    "545408A700000001": "bdb4930bb755c2c2162d34e5fbfde54d9decc426750a036da2b4044718cb4762",
    "545408A700000002": "c53055e50a50e9ea64c7ed6117068d0b56ebd5a5959a3a175d02fdec41515a6a",
    "545408A700000003": "af3034acefc8e65a5918442de0f03e2a3db09747a2fdaca6ba263223be18d4e0",
}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("install_disc", type=Path, help="the Install disc ISO")
    parser.add_argument("destination", type=Path, help="folder to write the packages into")
    args = parser.parse_args()
    try:
        args.destination.mkdir(parents=True, exist_ok=True)
        with args.install_disc.open("rb") as stream:
            image = DiscImage(stream, args.install_disc.stat().st_size)
            for name, expected in PACKAGES.items():
                # find_file reports a missing file, as on the Play disc, which has no packages.
                entry = image.find_file(f"{FOLDER}/{name.lower()}")
                target = args.destination / name
                digest = hashlib.sha256()
                stream.seek(entry.offset)
                left = entry.length
                with target.open("wb") as out:
                    while left:
                        block = stream.read(min(left, 64 << 20))
                        if not block:
                            raise ValueError("the image ended inside a package")
                        digest.update(block)
                        out.write(block)
                        left -= len(block)
                if digest.hexdigest() != expected:
                    target.unlink()
                    raise ValueError(
                        f"{name} differs from the one this port was tested with: "
                        f"{digest.hexdigest()}"
                    )
                print(f"Wrote {target} ({entry.length} bytes)")
    except (OSError, ValueError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
