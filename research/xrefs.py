import re, struct, pefile, capstone, json, sys
PATH = r"C:/Program Files (x86)/Steam/steamapps/common/Hearts of Iron IV/hoi4.exe"
pe = pefile.PE(PATH, fast_load=True)
BASE = pe.OPTIONAL_HEADER.ImageBase
SEC = {s.Name.rstrip(b'\0').decode(): s for s in pe.sections}
def rva_of(off): return pe.get_rva_from_offset(off)
def off_of(rva): return pe.get_offset_from_rva(rva)

text = SEC['.text']; tdata = text.get_data(); t_rva = text.VirtualAddress; t_size = len(tdata)
# --- .pdata function table ---
pd = SEC['.pdata'].get_data(); p_rva = SEC['.pdata'].VirtualAddress
funcs = []
for i in range(0, len(pd) - 11, 12):
    b, e, u = struct.unpack_from('<III', pd, i)
    if b and e > b: funcs.append((b, e, u))
funcs.sort()
import bisect
starts = [f[0] for f in funcs]
def func_at(rva):
    i = bisect.bisect_right(starts, rva) - 1
    if i >= 0 and funcs[i][0] <= rva < funcs[i][1]: return funcs[i]
    return None

# --- target strings (profiler markers and other notable strings) ---
targets = {}
for off in [0x2b7b288,0x2b7b2a0,0x2b7b2b8,0x2b7b2d0,0x2b7b2e8,0x2b7b308,0x2b7b320,0x2b7b338,0x2b7b3f0,0x2b7b408,0x2b7b418,0x2b7b430,0x2b7b448,0x2b7b460,0x2b7b478,0x2b7ba0,0x2b7bca0]:
    pass
d = open(PATH,'rb').read()
for m in re.finditer(rb'[\x20-\x7e]{4,}', d[0x2b7a000:0x2b7c600]):
    s = m.group(0).decode('latin1')
    if re.match(r'^[A-Za-z_][\w:<>,~ ]*\.[A-Za-z_]\w+$', s):
        targets[rva_of(0x2b7a000+m.start())] = s
print("markers:", len(targets))

# --- scan .text for REX.W lea reg,[rip+disp32] (48/4c 8d modrm) ---
hits = []
for r in (0x48, 0x4C, 0x49, 0x4D):
    for reg in range(8):
        pat = bytes([r, 0x8D, 0x05 | (reg << 3)])
        pos = 0
        while True:
            i = tdata.find(pat, pos)
            if i < 0: break
            pos = i + 1
            if i + 7 > t_size: continue
            disp = struct.unpack_from('<i', tdata, i + 3)[0]
            ins_rva = t_rva + i
            tgt = ins_rva + 7 + disp
            if tgt in targets:
                f = func_at(ins_rva)
                hits.append((targets[tgt], ins_rva, f[0] if f else None, f[1] if f else None, r, reg))
print("xref hits:", len(hits))
seen = {}
for name, ins, fb, fe, r, reg in sorted(hits, key=lambda x: x[1]):
    print(f"{name:32s} xref={ins:#x} func={fb and hex(fb)} end={fe and hex(fe)} len={fe-fb if fb else 0} rex={r:#x} reg={reg}")
json.dump([{"name":n,"xref":i,"func":f,"end":e} for n,i,f,e,_,_ in hits], open('research/marker_xrefs.json','w'), indent=1)
