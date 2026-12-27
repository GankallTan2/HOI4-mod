import csv, json, struct, bisect, collections, sys
PATH = r"C:/Program Files (x86)/Steam/steamapps/common/Hearts of Iron IV/hoi4.exe"
CSV = sys.argv[1] if len(sys.argv) > 1 else r"C:/Program Files (x86)/Steam/steamapps/common/Hearts of Iron IV/hoi4_mt_profile.csv"
data = open(PATH, 'rb').read()
pe = struct.unpack_from('<I', data, 0x3C)[0]
nsec = struct.unpack_from('<H', data, pe+6)[0]; optsz = struct.unpack_from('<H', data, pe+20)[0]; opt = pe+24
secs = []
so = opt + optsz
for i in range(nsec):
    name = data[so+i*40:so+i*40+8].rstrip(b'\0').decode()
    vsz, va, rsz, rp = struct.unpack_from('<IIII', data, so+i*40+8)
    secs.append((name, va, vsz, rsz, rp))
def sec(name): return next(s for s in secs if s[0] == name)
_, tva, tvsz, _, trp = sec('.text')
tdata = data[trp:trp+tvsz]
_, pva, pvsz, _, prp = sec('.pdata')
funcs = []
for i in range(0, pvsz-11, 12):
    b, e, _ = struct.unpack_from('<III', data, prp+i)
    if b and e > b: funcs.append((b, e))
funcs.sort(); starts = [f[0] for f in funcs]; fset = set(starts)
def func_of(rva):
    i = bisect.bisect_right(starts, rva)-1
    if i >= 0 and funcs[i][0] <= rva < funcs[i][1]: return funcs[i][0]
    return 0
# marker labels
labels = {}
try:
    for r in json.load(open('research/profiled_functions.json')):
        labels[int(r['func_rva'],16)] = r['markers']
except FileNotFoundError: pass
# sample counts per function
cnt = collections.Counter()
for row in csv.DictReader(open(CSV)):
    f = func_of(int(row['rva'],16))
    if f: cnt[f] += int(row['count'])
total = sum(cnt.values())
# direct callers: E8 rel32 -> function start
callers = collections.defaultdict(collections.Counter)
pos = 0
while True:
    i = tdata.find(b'\xe8', pos)
    if i < 0 or i+5 > len(tdata): break
    pos = i+1
    disp = struct.unpack_from('<i', tdata, i+1)[0]
    callee = tva + i + 5 + disp
    if callee in fset:
        cf = func_of(tva + i)
        if cf: callers[callee][cf] += 1
print(f"total={total} distinct_funcs={len(cnt)}")
for f, c in cnt.most_common(18):
    print(f"\n[{c/total*100:5.1f}% {c:6d}] 0x{f:08X} size={next(e for b,e in funcs if b==f)-f} {labels.get(f,'')[:90]}")
    for cf, n in callers.get(f, collections.Counter()).most_common(4):
        print(f"    <- 0x{cf:08X} x{n} {labels.get(cf,'')[:90]}")
