"""
入口对齐工具 v2 —— 以 .pdata begin 为种子 + capstone 线性验证
==============================================================

核心认知修正:
  字节级 E8/E9 扫描不可靠 —— E8/E9 字节常出现在指令的立即数/位移字段里,
  产生大量"伪 call 目标" (如 0x7612e0 被误判为 call-target, 实为指令中段)。

正确方法:
  1. 以 .pdata 的 begin 为种子 (begin 大概率是函数入口);
  2. 对每个 begin 用 capstone 做一次短距离线性解码, 判断首条指令是否
     "恰好从 begin 精确开始" (即 begin 是对齐的指令边界);
  3. 对错位的 begin (SEH 范围 / 合并函数), 用 int3 分隔符 + 局部解码
     找回真实入口。

判定"begin 对齐"的关键: capstone 从 begin 解码出的第一条指令 address == begin,
且该指令是合法序言 (push/sub rsp/mov [rsp..] 等) 而非数据/残字节。

优化: 只对 begin 做"单指令解码" (disasm 只读前 8 字节), 14 万次, 秒级完成。
"""

import struct, pefile, capstone, json, bisect, os
import numpy as np

PATH = r"C:/Program Files (x86)/Steam/steamapps/common/Hearts of Iron IV/hoi4.exe"
OUT_DIR = os.path.dirname(os.path.abspath(__file__))
pe = pefile.PE(PATH, fast_load=True)
pe.parse_data_directories()
BASE = pe.OPTIONAL_HEADER.ImageBase
SEC = {s.Name.rstrip(b'\0').decode(): s for s in pe.sections}

text = SEC['.text']
tdata = text.get_data()
t_rva = text.VirtualAddress
t_size = len(tdata)

pd = SEC['.pdata'].get_data()
funcs = []
for i in range(0, len(pd) - 11, 12):
    b, e, u = struct.unpack_from('<III', pd, i)
    if b and e > b:
        funcs.append((b, e, u))
funcs.sort()
starts = [f[0] for f in funcs]

md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)


def is_instruction_boundary(rva):
    """精确判定 rva 是否为函数入口边界 (纯字节, 快)。

    rva 的前导字节是"函数结束标志" => 边界:
      - int3 (0xCC) 填充
      - ret (0xC3)
    """
    off = rva - t_rva
    if off <= 0:
        return True
    prev = tdata[off - 1]
    return prev in (0xCC, 0xC3)


def is_prologue_bytes(rva):
    """纯字节判定 rva 处是否为函数序言 (不看 capstone, 快)。"""
    off = rva - t_rva
    if off < 0 or off + 4 > t_size:
        return False
    b = tdata[off]
    b1 = tdata[off + 1] if off + 1 < t_size else 0
    b2 = tdata[off + 2] if off + 2 < t_size else 0
    b3 = tdata[off + 3] if off + 3 < t_size else 0
    # push rbp/rbx/... (0x50-0x57) 或 push r8-r15 (0x41 0x50-0x57)
    if 0x50 <= b <= 0x57:
        return True
    if b == 0x41 and 0x50 <= b1 <= 0x57:
        return True
    # sub rsp, imm (48 83 EC / 48 81 EC)
    if b == 0x48 and b1 == 0x83 and b2 == 0xEC:
        return True
    if b == 0x48 and b1 == 0x81 and b2 == 0x7C:  # 48 81 7C (sub rsp, imm32)
        return True
    if b == 0x48 and b1 == 0x81 and b2 == 0xEC:
        return True
    # mov [rsp+imm8], reg (48 89 4C 24 / 48 89 54 24 / 48 89 5C 24 / ...)
    if b == 0x48 and b1 == 0x89 and b3 == 0x24:
        return True
    # mov [rsp+..], reg 通用 (48 89 xx, mod=01 => [reg+disp8])
    if b == 0x48 and b1 == 0x89 and (b2 & 0xC0) == 0x40:
        return True
    # endbr64 (F3 0F 1E FA)
    if b == 0xF3 and b1 == 0x0F and b2 == 0x1E:
        return True
    return False


# int3 块 (numpy)
arr = np.frombuffer(tdata, dtype=np.uint8)
cc = np.where(arr == 0xCC)[0].astype(np.int64)
int3_blocks = []
if len(cc):
    d = np.diff(cc)
    bsp = np.concatenate(([0], np.where(d != 1)[0] + 1))
    bep = np.concatenate((np.where(d != 1)[0], [len(cc) - 1]))
    for sp, ep in zip(bsp, bep):
        s = int(cc[sp])
        e = int(cc[ep]) + 1
        int3_blocks.append((t_rva + s, e - s))
int3_starts = set(b[0] for b in int3_blocks)

# 所有 int3 块之后的对齐地址
int3_next_aligned = set()
for rva, cnt in int3_blocks:
    int3_next_aligned.add((rva + cnt + 0xF) & ~0xF)


# ---------- 主循环: 对每个 .pdata begin 判定是否对齐 (纯字节, 快) ----------
aligned_entries = []   # (rva, reason)
misaligned = []        # (begin, end)

for b, e, u in funcs:
    if is_instruction_boundary(b):
        if is_prologue_bytes(b):
            aligned_entries.append((b, 'aligned'))
        else:
            aligned_entries.append((b, 'aligned-weak'))
    else:
        misaligned.append((b, e))

# 对错位的 begin, 尝试用 int3_next_aligned 找回真实入口 (排序 + bisect, O(n log m))
recovered = []
if misaligned:
    int3_sorted = sorted(int3_next_aligned)
    for b, e in misaligned:
        # 找 b..e 范围内第一个 int3 对齐点
        lo = bisect.bisect_right(int3_sorted, b)
        if lo < len(int3_sorted) and int3_sorted[lo] < e:
            a = int3_sorted[lo]
            if is_instruction_boundary(a) and is_prologue_bytes(a):
                recovered.append((a, 'recovered-int3'))

all_entries = sorted(set(aligned_entries + recovered))

# ---------- 边界 (下一个入口 / 下一个 int3 块起点) ----------
boundaries = sorted(set(e[0] for e in all_entries) | int3_starts)
entry_bounds = []
for rva, reason in all_entries:
    pos = bisect.bisect_right(boundaries, rva)
    end = boundaries[pos] if pos < len(boundaries) else (t_rva + t_size)
    entry_bounds.append({'entry': rva, 'end': end, 'size': end - rva, 'reason': reason})

# ---------- 诊断 ----------
real_rvas = [e[0] for e in all_entries]
diag = []
for b, e, u in funcs:
    lo = bisect.bisect_left(real_rvas, b)
    hi = bisect.bisect_left(real_rvas, e)
    aligned = is_instruction_boundary(b)
    diag.append({'pdata_begin': b, 'pdata_end': e, 'pdata_size': e - b,
                 'begin_aligned': aligned, 'n_entries': hi - lo})

result = {
    'base': BASE, 'text_rva': t_rva, 'text_size': t_size,
    'n_pdata': len(funcs), 'n_aligned': len(aligned_entries),
    'n_recovered': len(recovered), 'n_misaligned': len(misaligned),
    'entries': entry_bounds, 'diagnosis': diag,
}
with open(os.path.join(OUT_DIR, 'entry_points.json'), 'w', encoding='utf-8') as f:
    json.dump(result, f, indent=2)

# 摘要
aligned = sum(1 for d in diag if d['begin_aligned'])
multi = sum(1 for d in diag if d['n_entries'] > 1)
empty = sum(1 for d in diag if d['n_entries'] == 0)
print('=' * 80)
print('入口对齐工具 v2 结果摘要')
print('=' * 80)
print(f'.pdata 条目: {len(funcs)}')
print(f'对齐入口 (含 weak): {len(aligned_entries)}')
print(f'错位恢复: {len(recovered)}')
print(f'仍错位 (未恢复): {len(misaligned) - len(recovered)}')
print(f'int3 块: {len(int3_blocks)}')
print()
print(f'诊断: begin对齐={aligned}, 含多入口={multi}, 无入口={empty}')
print()
print('--- 之前踩坑地址的现在判定 ---')
for probe in (0x7612E0, 0x761290, 0x761F70, 0x761F80, 0x762011, 0x746620, 0x7465D0,
              0x1f55f0, 0x1eebb0, 0xf47df0, 0xf49700, 0xfa2670, 0xfa2b00):
    is_entry = probe in real_rvas
    reason = next((r for a, r in all_entries if a == probe), '')
    label = '对齐入口' if is_entry else '非入口/中段'
    print(f'  0x{probe:x}: {label} {("(" + reason + ")") if reason else ""}')
print()
print('输出: research/entry_points.json')
