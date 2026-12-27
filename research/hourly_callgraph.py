import json, pefile, capstone, struct, bisect
from collections import defaultdict

PATH = r"C:/Program Files (x86)/Steam/steamapps/common/Hearts of Iron IV/hoi4.exe"
pe = pefile.PE(PATH, fast_load=True)
pe.parse_data_directories()
SEC = {s.Name.rstrip(b'\0').decode(): s for s in pe.sections}
BASE = pe.OPTIONAL_HEADER.ImageBase
text_raw = SEC['.text'].get_data()
t_rva = SEC['.text'].VirtualAddress

md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)

# markers
markers = {}
for e in json.load(open('research/profiled_functions.json')):
    markers[int(e['func_rva'], 16)] = e['markers']

# .pdata funcs
pd = SEC['.pdata'].get_data()
funcs = []
for i in range(0, len(pd) - 11, 12):
    b, e, u = struct.unpack_from('<III', pd, i)
    if b and e > b:
        funcs.append((b, e, u))
funcs.sort()
starts = [f[0] for f in funcs]

def func_at(rva):
    i = bisect.bisect_right(starts, rva) - 1
    if i >= 0 and funcs[i][0] <= rva < funcs[i][1]:
        return funcs[i]
    return None

def func_entry(rva):
    f = func_at(rva)
    return f[0] if f else rva

def get_func(start):
    f = func_at(start)
    if f is None:
        return None
    return f

def disasm_func(start):
    f = func_at(start)
    if f is None:
        return []
    s, e = f[0], f[1]
    return list(md.disasm(text_raw[t_rva+s: t_rva+e], BASE+s))

def analyze(start, depth, max_depth, visited, out):
    """Recursively collect call graph + country-loop detection."""
    if depth > max_depth:
        return
    f = func_at(start)
    if f is None:
        return
    s, e = f[0], f[1]
    size = e - s
    key = s
    if key in visited:
        return
    visited.add(key)

    insns = disasm_func(start)
    calls = []
    indirects = []
    # detect country-loop: lea/mov reading [reg+0x310] (array) and [reg+0x31C] (count)
    has_310 = any('0x310' in i.op_str for i in insns)
    has_31c = any('0x31c' in i.op_str or '0x31C' in i.op_str for i in insns)
    has_country_loop = has_310 and has_31c

    for i in insns:
        if i.mnemonic == 'call':
            if i.op_str.startswith('0x'):
                tgt = int(i.op_str, 16) - BASE
                calls.append(tgt)
            else:
                indirects.append((i.address - BASE, i.op_str))

    m = markers.get(s, '')
    out.append({
        'rva': s, 'size': size, 'depth': depth, 'marker': m,
        'calls': sorted(set(calls)), 'indirects': indirects,
        'country_loop': has_country_loop,
    })

    for t in calls:
        te = func_entry(t)
        # only recurse into "interesting" functions: >500 bytes (skip tiny getters/asserts)
        tf = func_at(t)
        if tf and (tf[1]-tf[0]) > 500 and te not in visited:
            analyze(te, depth+1, max_depth, visited, out)

out = []
visited = set()
analyze(0x1f55f0, 0, 3, visited, out)

# print tree
print("=" * 100)
print("gamestate.hourly (0x1f55f0) 递归调用树  (只展开 >500B 的子函数, 深度<=3)")
print("=" * 100)
for o in out:
    indent = "  " * o['depth']
    loop = "  <== COUNTRY LOOP [0x310]/[0x31C]" if o['country_loop'] else ""
    mk = f" [{o['marker'][:50]}]" if o['marker'] else ""
    print(f"{indent}0x{o['rva']:x}  ({o['size']}B){mk}{loop}")
    for c in o['calls']:
        cf = func_at(c)
        csize = (cf[1]-cf[0]) if cf else '?'
        # only show children that are >500B (the ones we recurse into) or have markers
        if isinstance(csize, int) and csize > 500:
            print(f"{indent}  -> 0x{c:x} ({csize}B)")
    if o['indirects']:
        for a, op in o['indirects']:
            print(f"{indent}  [indirect] {a:#x}: call {op}")

# save json
json.dump(out, open('research/hourly_callgraph.json','w'), indent=1)
print()
print(f"saved research/hourly_callgraph.json ({len(out)} functions)")
