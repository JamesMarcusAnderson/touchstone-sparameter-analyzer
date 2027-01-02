#!/usr/bin/env python3
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def derived():
    points = 0
    with open(os.path.join(ROOT, "examples", "sample.s2p")) as fh:
        for line in fh:
            if line[:1].isdigit():
                points += 1
    dip_d = None
    dip_z = None
    with open(os.path.join(ROOT, "examples", "tdr.csv")) as fh:
        header = fh.readline()
        for line in fh:
            parts = line.strip().split(",")
            if len(parts) != 2:
                continue
            d = float(parts[0])
            z = float(parts[1])
            if 0.03 <= d <= 1.5 and (dip_z is None or z < dip_z):
                dip_z = z
                dip_d = d
    return {"points": points, "dip_d": "%.4f" % dip_d,
            "dip_z": "%.2f" % dip_z}


def drifts():
    d = derived()
    with open(os.path.join(ROOT, "README.md")) as fh:
        readme = fh.read()
    out = []
    m = re.search(r"(\d+)-point sweep", readme)
    if not m or int(m.group(1)) != d["points"]:
        out.append({"path": "README.md",
                    "old": m.group(0) if m else "",
                    "new": "%d-point sweep" % d["points"],
                    "claim": "sweep_points"})
    m = re.search(r"dips to ([\d.]+) ohm at ([\d.]+) m", readme)
    if not m or m.group(1) != d["dip_z"] or m.group(2) != d["dip_d"]:
        out.append({"path": "README.md",
                    "old": m.group(0) if m else "",
                    "new": "dips to %s ohm at %s m" % (d["dip_z"], d["dip_d"]),
                    "claim": "tdr_dip"})
    return out


def main():
    d = drifts()
    score = 1000 - 100 * len(d)
    if not os.path.isfile(os.path.join(ROOT, "AUTONOMY.md")):
        score -= 25
    if len(sys.argv) > 1 and sys.argv[1] == "--edits":
        print(json.dumps([e for e in d if e["old"]]))
    else:
        print(score)
    return 0


if __name__ == "__main__":
    sys.exit(main())
