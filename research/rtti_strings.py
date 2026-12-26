import re, pefile, json
pe = pefile.PE(r"C:/Program Files (x86)/Steam/steamapps/common/Hearts of Iron IV/hoi4.exe", fast_load=True)
base = pe.OPTIONAL_HEADER.ImageBase
kw = re.compile(r'(DailyUpdate|UpdateAI|PdxParallelFor|ParallelFor|CCombat|CGameState|CAICore|SubScheduled|CPopGroup|SessionUpdate|CUpdate)', re.I)
strings = []
for sec in pe.sections:
    name = sec.Name.rstrip(b'\0').decode()
    data = sec.get_data(); va = base + sec.VirtualAddress
    for m in re.finditer(rb'[\x20-\x7e]{8,}', data):
        s = m.group(0).decode('latin1')
        if (s.startswith('.?A') or 'PdxParallel' in s) and kw.search(s):
            strings.append((va + m.start(), name, s))
print("rtti strings of interest:", len(strings))
import collections
print(collections.Counter(x[1] for x in strings))
for a, n, s in strings[:40]:
    print(hex(a), n, s[:170])
json.dump([[a, n, s] for a, n, s in strings], open('research/rtti_of_interest.json', 'w'), indent=0)
