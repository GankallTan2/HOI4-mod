#!/usr/bin/env python3
"""Map hoi4_mt_profile.csv samples (module RVAs) to functions and profiler markers.

Usage:
    python tools/profile_report.py [path\\to\\hoi4_mt_profile.csv] [--top 30] [--out report.txt]
Requires: pefile (pip install pefile)
"""
import argparse
import bisect
import csv
import json
import os
import struct
import sys

DEFAULT_EXE = r"C:\Program Files (x86)\Steam\steamapps\common\Hearts of Iron IV\hoi4.exe"
DEFAULT_CSV = r"C:\Program Files (x86)\Steam\steamapps\common\Hearts of Iron IV\hoi4_mt_profile.csv"


def load_funcs(pe_path):
    data = open(pe_path, "rb").read()
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    optsz = struct.unpack_from("<H", data, pe + 20)[0]
    opt = pe + 24
    secs = []
    so = opt + optsz
    for i in range(nsec):
        name = data[so + i * 40: so + i * 40 + 8].rstrip(b"\0").decode("latin1")
        vsz, va, rsz, rp = struct.unpack_from("<IIII", data, so + i * 40 + 8)
        secs.append((name, va, vsz, rp))
    pdata = next((s for s in secs if s[0] == ".pdata"), None)
    if not pdata:
        raise SystemExit(".pdata not found")
    _, pva, pvsz, prp = pdata
    funcs = []
    for i in range(0, pvsz - 11, 12):
        b, e, _ = struct.unpack_from("<III", data, prp + i)
        if b and e > b:
            funcs.append((b, e))
    funcs.sort()
    return funcs, [f[0] for f in funcs]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("csv", nargs="?", default=DEFAULT_CSV)
    ap.add_argument("--exe", default=DEFAULT_EXE)
    ap.add_argument("--labels", default=os.path.join(os.path.dirname(__file__), "..", "research", "profiled_functions.json"))
    ap.add_argument("--top", type=int, default=30)
    ap.add_argument("--out", default="")
    args = ap.parse_args()

    if not os.path.exists(args.csv):
        sys.exit(f"profile csv not found: {args.csv}")

    funcs, starts = load_funcs(args.exe)
    labels = {}
    if os.path.exists(args.labels):
        for row in json.load(open(args.labels, encoding="utf-8")):
            labels[int(row["func_rva"], 16)] = row["markers"].split(";")

    per_func = {}
    total = 0
    unattributed = 0
    with open(args.csv, encoding="utf-8") as f:
        first = f.readline().strip()
        incl = False
        if first.startswith("#total="):
            incl = True
            total = int(first.split("=", 1)[1])
            header = f.readline().strip().split(",")
        else:
            header = first.split(",")
        for vals in csv.reader(f):
            if len(vals) < 2:
                continue
            row = dict(zip(header, vals))
            rva = int(row.get("func_rva", row.get("rva")), 16)
            cnt = int(row["count"])
            if not incl:
                total += cnt
            if incl:
                per_func[rva] = per_func.get(rva, 0) + cnt
            else:
                i = bisect.bisect_right(starts, rva) - 1
                if i >= 0 and funcs[i][0] <= rva < funcs[i][1]:
                    per_func[funcs[i][0]] = per_func.get(funcs[i][0], 0) + cnt
                else:
                    unattributed += cnt

    if total == 0:
        sys.exit("no samples in csv (profiler not active or game too short)")

    lines = []
    mode = "inclusive (stack frames)" if incl else "leaf (RIP)"
    lines.append(f"mode={mode} samples total={total} functions={len(per_func)} unattributed={unattributed} ({unattributed/total*100:.1f}%)")
    lines.append(f"{'%':>6} {'samples':>8} {'func_rva':>10} {'size':>6}  markers")
    for fb, cnt in sorted(per_func.items(), key=lambda kv: -kv[1])[: args.top]:
        i = bisect.bisect_right(starts, fb) - 1
        size = (funcs[i][1] - funcs[i][0]) if (i >= 0 and funcs[i][0] == fb) else (funcs[i][1] - fb if i >= 0 and funcs[i][0] <= fb < funcs[i][1] else 0)
        ms = labels.get(fb, [])
        pretty = ", ".join(m for m in ms if m and not m.startswith("."))[:150]
        lines.append(f"{cnt/total*100:5.1f}% {cnt:8d} 0x{fb:08X} {size:6d}  {pretty}")
    text = "\n".join(lines)
    print(text)
    if args.out:
        open(args.out, "w", encoding="utf-8").write(text + "\n")


if __name__ == "__main__":
    main()
