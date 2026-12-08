"""List the images inside GLB files with their pixel size and estimated GPU memory (RGBA + mips).
   python host/win/glbtex.py web/assets/*.glb
SPDX-License-Identifier: MIT"""
import glob, json, struct, sys


def dims(b):
    if b[:8] == b"\x89PNG\r\n\x1a\n":
        return struct.unpack(">II", b[16:24])
    if b[:2] == b"\xff\xd8":
        i = 2
        while i < len(b):
            if b[i] != 0xFF:
                i += 1
                continue
            m = b[i + 1]
            if m in (0xC0, 0xC1, 0xC2):
                h, w = struct.unpack(">HH", b[i + 5:i + 9])
                return w, h
            i += 2 + struct.unpack(">H", b[i + 2:i + 4])[0]
    if b[:4] == b"RIFF":
        return ("webp", 0)
    return (0, 0)


tot = 0
for f in sorted(sum((glob.glob(a) for a in sys.argv[1:]), [])):
    b = open(f, "rb").read()
    n = struct.unpack_from("<I", b, 12)[0]
    g = json.loads(b[20:20 + n])
    bin_off = 20 + n + 8
    sizes = []
    mb = 0
    for im in g.get("images", []):
        bv = g["bufferViews"][im["bufferView"]]
        data = b[bin_off + bv.get("byteOffset", 0): bin_off + bv.get("byteOffset", 0) + bv["byteLength"]]
        w, h = dims(data)
        sizes.append("%sx%s" % (w, h))
        if isinstance(w, int):
            mb += w * h * 4 * 1.33 / 1e6
    tot += mb
    print("%-18s %3d images  %6.1f MB GPU  %s" % (f.replace("\\", "/").split("/")[-1], len(sizes), mb, " ".join(sizes)))
print("total %.0f MB" % tot)
