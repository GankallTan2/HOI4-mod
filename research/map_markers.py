import re, struct, bisect, pefile, json, csv
PATH = r"C:/Program Files (x86)/Steam/steamapps/common/Hearts of Iron IV/hoi4.exe"
pe = pefile.PE(PATH, fast_load=True)
BASE = pe.OPTIONAL_HEADER.ImageBase
SEC = {s.Name.rstrip(b'\0').decode(): s for s in pe.sections}
d = open(PATH, 'rb').read()

# 1) profiler-style strings: NameSpace.Method
pat = re.compile(rb'[A-Za-z_][\w:<>~, ]{2,40}\.[A-Za-z_]\w{2,40}')
strings = {}
for s in pe.sections:
    if s.Name.rstrip(b'\0') not in (b'.rdata', b'.data'): continue
    data = s.get_data(); va = s.VirtualAddress
    for m in re.finditer(rb'[\x20-\x7e]{4,}', data):
        txt = m.group(0).decode('latin1')
        if ' ' not in txt and '.' in txt:
            strings[va + m.start()] = txt
print("marker strings:", len(strings))

# 2) .pdata function table
pd = SEC['.pdata'].get_data(); p_rva = SEC['.pdata'].VirtualAddress
funcs = []
for i in range(0, len(pd)-11, 12):
    b, e, u = struct.unpack_from('<III', pd, i)
    if b and e > b: funcs.append((b, e))
funcs.sort(); starts = [f[0] for f in funcs]
def func_at(rva):
    i = bisect.bisect_right(starts, rva)-1
    if i >= 0 and funcs[i][0] <= rva < funcs[i][1]: return funcs[i]
    return None

# 3) scan .text for REX.W lea reg,[rip+disp32]
t = SEC['.text']; tb = t.get_data(); tr = t.VirtualAddress; tn = len(tb)
found = {}
for rex in (0x48, 0x4c, 0x49, 0x4d):
    for reg in range(8):
        p = bytes([rex, 0x8d, 0x05 | (reg << 3)])
        pos = 0
        while True:
            i = tb.find(p, pos)
            if i < 0: break
            pos = i + 1
            if i + 7 > tn: continue
            disp = struct.unpack_from('<i', tb, i+3)[0]
            tgt = tr + i + 7 + disp
            if tgt in strings:
                f = func_at(tr + i)
                if f:
                    found.setdefault(f[0], set()).add(strings[tgt])
print("functions with marker xref:", len(found))
rows = []
for fb, names in found.items():
    fe = next(e for b, e in funcs if b == fb)
    main = sorted(names, key=len)[0]
    rows.append({"func_rva": hex(fb), "size": fe-fb, "markers": ";".join(sorted(names))})
rows.sort(key=lambda x: -x["size"])
with open('research/profiled_functions.json', 'w') as fp: json.dump(rows, fp, indent=1)
for r in rows[:35]:
    print(f"{r['func_rva']:10s} size={r['size']:6d}  {r['markers'][:110]}")
