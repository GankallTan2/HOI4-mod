import struct, bisect
import pefile, capstone

PATH = r"C:/Program Files (x86)/Steam/steamapps/common/Hearts of Iron IV/hoi4.exe"
pe = pefile.PE(PATH, fast_load=True)
BASE = pe.OPTIONAL_HEADER.ImageBase
SEC = {s.Name.rstrip(b'\0').decode(): s for s in pe.sections}

text = SEC['.text'].get_data()
t_rva = SEC['.text'].VirtualAddress
t_size = len(text)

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

md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
md.detail = True

TARGET = 0x2B4  # country + 0x2B4

results = []  # list of dicts

# We scan every instruction; for mem operands check if any has disp == 0x2B4
for ins in md.disasm(text, t_rva):
    # only consider instructions with memory operands
    found = None
    ops = ins.operands
    # find the FIRST operand that is memory and has disp==0x2B4
    # (write => operand 0 is the mem destination; read => operand 0 is mem source, or mem appears as operand 1)
    mem_idx = None
    for i, op in enumerate(ops):
        if op.type == capstone.x86.X86_OP_MEM and op.mem.disp == TARGET:
            mem_idx = i
            break
    if mem_idx is None:
        continue
    # determine access type
    op = ops[mem_idx]
    # write if mem is operand 0 and the instruction writes (mov/add/inc/... dest)
    groups = set(ins.groups)
    # capstone gives id of instruction
    idn = ins.id
    # classify
    is_write = False
    # write-instructions set (mnemonic based)
    write_mnemonics = {
        'mov','movabs','lea','add','sub','inc','dec','and','or','xor','not','neg',
        'shl','shr','sar','rol','ror','sal','shld','shrd','imul','mul','adc','sbb',
        'cmpxchg','xchg','xadd','btc','btr','bts','bts','lock','movq','movd','movss','movsd',
        'fld','fstp','fst','stos','scas','cmps','bts',
    }
    mnem = ins.mnemonic.lower()
    # For memory operand at index 0, almost always a write (except cmp/test/load where it's source)
    read_only_mnemonics = {'cmp','test','push','movzx','movsx','movsxd','lea','mov','movabs','movq','movd','movss','movsd','prefetch','jmp','call','fld','lddqu','cvtsi2sd','vpbroadcastd'}
    # Determine: if operand 0 is mem => usually write, unless read-only mnemonic
    if mem_idx == 0:
        if mnem in ('cmp','test','push','call','jmp'):
            is_write = False
        elif mnem in ('mov','movabs','movq','movd','movss','movsd') and len(ops) == 2:
            # mov mem,reg  -> write ; mov reg,mem -> read ; but if operand 0 is mem it's dest -> write
            is_write = True
        elif mnem == 'lea':
            is_write = True  # lea writes address into register, but mem op here would be source? lea has mem as operand1
        else:
            is_write = True
    else:
        # mem as operand 1 => read (source), except cmpxchg/xadd/xchg where operand1 can be written
        if mnem in ('cmpxchg','xchg','xadd','bts','btr','btc'):
            is_write = True
        else:
            is_write = False

    f = func_at(ins.address)
    results.append({
        'rva': ins.address,
        'mnem': ins.mnemonic,
        'opstr': ins.op_str,
        'write': is_write,
        'func': f[0] if f else None,
        'func_end': f[1] if f else None,
        'bytes': ins.bytes.hex(),
    })

print(f"total instructions touching [reg+0x2B4]: {len(results)}")
writes = [r for r in results if r['write']]
reads = [r for r in results if not r['write']]
print(f"writes: {len(writes)}  reads: {len(reads)}")
print()
print("=" * 100)
print("WRITES (candidate points that set +0x2B4 to nonzero):")
print("=" * 100)
for r in sorted(writes, key=lambda x: x['rva']):
    print(f"{r['rva']:#010x}  {r['mnem']:10s} {r['opstr']:40s}  func={r['func'] and hex(r['func'])} end={r['func_end'] and hex(r['func_end'])}")
print()
print("=" * 100)
print("READS:")
print("=" * 100)
for r in sorted(reads, key=lambda x: x['rva']):
    print(f"{r['rva']:#010x}  {r['mnem']:10s} {r['opstr']:40s}  func={r['func'] and hex(r['func'])} end={r['func_end'] and hex(r['func_end'])}")

# summary by function for writes
from collections import Counter
wc = Counter(hex(r['func']) for r in writes if r['func'])
print()
print("=" * 100)
print("WRITE sites grouped by function:")
print("=" * 100)
for fn, cnt in wc.most_common():
    print(f"  {fn}: {cnt} write site(s)")
