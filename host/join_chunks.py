#!/usr/bin/env python3
"""Join norpull.py chunks (c_<offset>.bin) into one image, refusing gaps.

    python3 join_chunks.py nor_dump nor.bin [--total 0x4000000]
"""
import argparse
import hashlib
import os
import re

ap = argparse.ArgumentParser()
ap.add_argument("folder")
ap.add_argument("out")
ap.add_argument("--total", type=lambda x: int(x, 0), default=0x4000000)
a = ap.parse_args()

chunks = sorted((int(m.group(1), 16), f) for f in os.listdir(a.folder)
                for m in [re.fullmatch(r"c_([0-9a-f]{8})\.bin", f)] if m)
pos = 0
h = hashlib.md5()
with open(a.out, "wb") as o:
    for off, f in chunks:
        if off != pos:
            raise SystemExit("gap: expected chunk at 0x%08x, next is 0x%08x" % (pos, off))
        d = open(os.path.join(a.folder, f), "rb").read()
        o.write(d)
        h.update(d)
        pos += len(d)
if pos != a.total:
    raise SystemExit("incomplete: %d of %d bytes (0x%x)" % (pos, a.total, pos))
print("%s: %d bytes, md5 %s" % (a.out, pos, h.hexdigest()))
