#!/usr/bin/env python3
"""Print PE fingerprint / export count for a game executable.

Usage:
    python tools/target_info.py ["C:\\...\\hoi4.exe"]

The fingerprint (TimeDateStamp + SizeOfImage) is what src/fingerprint.h pins.
"""
import os
import struct
import sys

DEFAULT = r"C:\Program Files (x86)\Steam\steamapps\common\Hearts of Iron IV\hoi4.exe"


def main() -> int:
    path = sys.argv[1] if len(sys.argv) > 1 else DEFAULT
    data = open(path, "rb").read()
    if data[:2] != b"MZ":
        print("not a PE file")
        return 1
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    machine, nsec, tds = struct.unpack_from("<HHI", data, pe + 4)
    optsz = struct.unpack_from("<H", data, pe + 20)[0]
    opt = pe + 24
    magic = struct.unpack_from("<H", data, opt)[0]
    if magic != 0x20B:
        print("not PE32+ (x64)")
        return 1
    size_of_image = struct.unpack_from("<I", data, opt + 56)[0]
    exp_rva, exp_sz = struct.unpack_from("<II", data, opt + 112)

    print(f"file            : {os.path.abspath(path)}")
    print(f"size            : {len(data)} bytes")
    print(f"Machine         : 0x{machine:04X} (AMD64 expected 0x8664)")
    print(f"TimeDateStamp   : 0x{tds:08X}")
    print(f"SizeOfImage     : 0x{size_of_image:08X}")
    print(f"Export dir RVA  : 0x{exp_rva:X} ({exp_sz} bytes)")

    if exp_rva:
        secs = []
        so = opt + optsz
        for i in range(nsec):
            vsz, va, rsz, rp = struct.unpack_from("<IIII", data, so + i * 40 + 8)
            secs.append((va, vsz, rsz, rp))

        def r2o(rva: int):
            for va, vsz, rsz, rp in secs:
                if va <= rva < va + max(vsz, rsz):
                    return rp + rva - va
            return None

        o = r2o(exp_rva)
        if o:
            nname = struct.unpack_from("<I", data, o + 24)[0]
            print(f"Exports         : {nname}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
