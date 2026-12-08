"""Print what a GLB contains: nodes (tree), skins/bones, animations, materials, triangles, bounds.
   python host/win/glbinfo.py file.glb [--nodes]
SPDX-License-Identifier: MIT"""
import json, struct, sys


def load(path):
    b = open(path, "rb").read()
    magic, ver, length = struct.unpack_from("<III", b, 0)
    assert magic == 0x46546C67, "not a GLB"
    clen, ctype = struct.unpack_from("<II", b, 12)
    return json.loads(b[20:20 + clen])


def main():
    path = sys.argv[1]
    g = load(path)
    nodes = g.get("nodes", [])
    acc = g.get("accessors", [])
    tris = 0
    for m in g.get("meshes", []):
        for p in m["primitives"]:
            if "indices" in p:
                tris += acc[p["indices"]]["count"] // 3
            else:
                tris += acc[p["attributes"]["POSITION"]]["count"] // 3
    print("%s: %d nodes, %d meshes, %d tris, %d materials, %d textures, %d skins, %d animations" % (
        path.split("\\")[-1].split("/")[-1], len(nodes), len(g.get("meshes", [])), tris, len(g.get("materials", [])),
        len(g.get("textures", [])), len(g.get("skins", [])), len(g.get("animations", []))))
    print("copyright:", g.get("asset", {}).get("copyright"))
    print("materials:", ", ".join(m.get("name", "?") for m in g.get("materials", [])))
    for a in g.get("animations", []):
        print("  anim", a.get("name"), len(a["channels"]), "channels")
    for s in g.get("skins", []):
        print("  skin joints:", ", ".join(nodes[j].get("name", "?") for j in s["joints"]))
    # bounds from POSITION accessors (local, ignores node transforms)
    lo = [1e9] * 3; hi = [-1e9] * 3
    for m in g.get("meshes", []):
        for p in m["primitives"]:
            a = acc[p["attributes"]["POSITION"]]
            if "min" in a:
                lo = [min(lo[i], a["min"][i]) for i in range(3)]
                hi = [max(hi[i], a["max"][i]) for i in range(3)]
    print("mesh bounds (local):", [round(x, 3) for x in lo], [round(x, 3) for x in hi])
    if "--nodes" in sys.argv:
        kids = set(c for n in nodes for c in n.get("children", []))

        def walk(i, d):
            n = nodes[i]
            extra = []
            if "mesh" in n: extra.append("mesh")
            if "translation" in n: extra.append("t=" + ",".join("%.3f" % v for v in n["translation"]))
            if "rotation" in n: extra.append("r=" + ",".join("%.3f" % v for v in n["rotation"]))
            print("  " * d + "- %s %s" % (n.get("name", i), " ".join(extra)))
            for c in n.get("children", []):
                walk(c, d + 1)
        for i in range(len(nodes)):
            if i not in kids:
                walk(i, 1)


main()
