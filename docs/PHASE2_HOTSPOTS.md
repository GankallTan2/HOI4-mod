# Phase 2 进度：热点函数发现（2026-12-26）

目标二进制：`hoi4.exe` 1.20.2.1，`TimeDateStamp=0x6B201DE4`，`SizeOfImage=0x038B5000`。

## 方法

1. 二进制带完整 RTTI（21,515 个 `.?AV` 名称）和 `.pdata` 异常表（可精确划出每个函数边界）。
2. `.rdata/.data` 中存在大量 `Namespace.Method` 形式的 profiler 标记字符串（26,173 条），
   通过扫描 `.text` 中 `lea reg,[rip+disp32]` 对这些字符串的引用，可把标记映射回具体函数。
3. 目前已把 576 个带标记引用的函数写入 `research/profiled_functions.json`（含函数 RVA、大小、全部标记）。

复现脚本：
- `research/rtti_strings.py`：RTTI 名称扫描
- `research/xrefs.py`：`CAICore.*` / `Module.*` 标记 → 函数边界（含 `.pdata` 查找）
- `research/map_markers.py`：全量标记 → 函数映射

## 首批候选（RVA 为相对 `ImageBase=0x140000000`）

| RVA | 大小 | 主要标记 | 备注 |
|---|---:|---|---|
| `0x1eb200` | 6009 | `gamestate.daily`, `country.daily_parallel`, `country.post_daily_parallel`, `daily.occupation_update`, `daily.strategic_region_update`, `state.daily_parallel`, `states.daily`, `tech_share.daily` | 日结入口；已经含 parallel 路径，是重点分析对象 |
| `0x7307f0` | 2915 | `country.daily`, `army.daily`, `fleets.daily`, `railway_guns.daily`, `trade_influence.daily`, `country.queued_events` | 国家/军队日更 |
| `0xbff440` | 2913 | `politics.daily` | 政治日更 |
| `0xedd490` | 2315 | `production.daily_serial` | 名称即 `_serial`，优先候选 |
| `0xda4700` | 2028 | `diplomacy.daily` | 外交日更 |
| `0xd19050` | 1308 | `resources.daily` | 资源日更 |
| `0xcb1100` | 1100 | `airmanager.daily` | 空军管理 |
| `0xc6ca90` | 712 | `leaders.daily` | 将领 |
| `0x1414180` | 551 | `logistics.postdailythreaded` | 已名为 threaded |
| `0x723f00` | 9015 | `country.calc_modifier` | 大函数，修饰符重算 |
| `0x6b0740` | 2518 | `focusweight.daily` | AI 国策权重 |
| `0x2e96f0` | 2335 | `nationalfocus.daily` | 国策 |
| `0x1f3890` | 6424 | `gamestate.yearly` | 年结 |
| `0x1f9910` | 1716 | `gamestate.monthly` | 月结 |
| `0x1f55f0` | 4834 | `gamestate.hourly` | 时更 |
| `0x2089c0` | 896 | `gamestate.weekly` | 周更 |
| `0x1faa30` | 606 | `CGameState.ProcessDeferredTargetedDecisions` | 国策/事件延迟目标 |
| `0x20dd740` 等 | 68 | `CAICore.DailyUpdate` 等包装 | 仅 profiler scope + 调用真实实现 |
| `0x20dd890` | 859 | `CAICore.update_parallel` | AI 并行调度已有实现 |

## 关键判断

- 引擎**已经**大量使用 `PdxParallelFor`（RTTI 中可见 `DailyUpdate@CGameState`、`DoAIHourlyUpdates`、`DoCountryHourlyUpdates`、`ProcessAIHourlyUpdate` 等 lambda 名称），并已有 `daily_parallel` / `post_daily_parallel` / `postdailythreaded` 路径。
- 因此 Phase 2 不应假设"全部串行"；需要先通过采样确认哪些标记耗时最多、哪些函数在主线程上仍然串行，再挑 1 个低风险函数做并行化试点。
- 候选试点优先级：`production.daily_serial`（名字明确为 serial）→ `country.calc_modifier` → `focusweight.daily` → `gamestate.yearly/monthly`。

## 下一步

1. [已完成 v0.2.0] 只读主线程 RIP 采样器：DLL 在游戏目录生成 `hoi4_mt_profile.csv`（每 10ms 采样，10s 原子落盘）。
2. 用真实存档跑一局（建议 10 分钟以上，含一次战争动员/战斗），把 `hoi4_mt_profile.csv` 用 `python tools/profile_report.py` 归因到函数与标记。
3. 选一个热点做并行化试点；必须先通过影子校验（原/新结果逐项对比）与固定种子 30 天存档一致性，才允许默认开启。

## 采样分析使用方式（v0.2.0）

1. 把 `dist/version.dll`、`dist/hoi4_mt.ini`（默认 `Sampling=1`）放在 `hoi4.exe` 同目录。
2. 启动游戏正常玩一段时间（建议至少 5–10 分钟，覆盖日常推进与战斗），退出。
3. 游戏目录会出现 `hoi4_mt.log` 与 `hoi4_mt_profile.csv`。
4. 运行 `python tools/profile_report.py "<游戏目录>\hoi4_mt_profile.csv"` 得到按函数汇总的采样占比表。
5. 注意：采样器只读取主线程 RIP，不修改任何游戏状态；只会带来极小的 Suspend/Resume 开销。


## 首次实测（2026-12-27，v0.2.0 叶子采样）

- 对局：KR，1946 年存档，游戏内时间高速推进；采样约 2h19m，共 563,362 个有效样本，失败 0。
- 归因：6121 个函数；10.9% 样本不在 .pdata 函数边界内。
- 结论：Top 叶子几乎全是渲染/UI/特效（模型挂点 `has no attachment node named`、FX/粒子、地图界面等），占用主线程绝大多数时间；带 profiler 标记的函数仅占 0.2%（`interface.tick`、`adjacency.tick`、`gamestate.hourly`、`country.calc_modifier`、`production.daily_serial` 等零星出现）。
- 含义：主线程瓶颈首先是渲染/UI 而非日结逻辑；仅凭叶子 RIP 无法把耗时归到 `gamestate.daily` 等父阶段，需要包含式调用栈。v0.3.0 已加入 x64 栈回溯（`RtlVirtualUnwind`）输出 `hoi4_mt_profile.csv_incl.csv`，待下一轮实测。

## 反向核查：`0x7612E0`（UpdateUnits）是否真并行（2026-12-27）

结论：**不并行**。`0x1EEBB0` 虽带有 `hourly_parallel` 的 profiler 标记字符串，但它是主线程独占、按国家串行执行。

### 调用链与循环
- `gamestate.hourly` `0x1F55F0` → `call 0x1EEBB0`（`0x1F6363`）。
- `0x1EEBB0`（4972 B；引用标记 `preHourlyUpdate` / `hourly_parallel` / `hourlyUpdateUnits` / `HourlyCountryComponentUpdate` / `countryHourlyUpdateOnlyChangeSafePrivateAndCache` / `postHourlyUpdate`）在 `0x1EFB02..0x1EFBC6` 有普通 for 循环：
  - `r12` 下标，`r13 = [rdi+0x31C]` 国家数，`[rdi+0x310]` 国家对象数组。
  - 循环体：取 `country=[arr+r12*8]` → `[country+0x484] <= 0` 则跳过 → `call 0x7612E0`（UpdateUnits）→ `call 0x75FC00` → 可选调试段 → `inc r12; cmp r12,r13; jl`。
  - 无锁/原子/任务派发/线程等待。
- `0x7612E0` 只此一个调用点（`0x1EFB1A`）。自身 59 个 call：54 个直接调用（6 处 gamestate 断言、条件变量辅助、若干子函数），5 个虚调用（vtable `+0x90`/`+0xF8`/`+0x10`，对象虚方法，不是调度器）。无 `CreateThread`/`Wait*`/`ReleaseSemaphore`/`SetEvent`。

### 线程断言位置
1. **主线程断言（父函数 `0x1EEBB0`）**
   - 字符串 `ThreadIsMainThread() && "Should not be called in a thread"` RVA `0x27A1C08`（VA `0x1427A1C08`）。
   - 检查：`0x1EEE04` 通过后，`0x1EEE16 call 0x142561120`（`ThreadIsMainThread()`，读全局对象 `+0x20` 字节；全引擎 101 个调用点），失败走到 `0x1EEE49` 组装断言、`0x1EEE64 int3`。
   - 也就是说整段 hourly（含 UpdateUnits 循环）被强制只能在主线程跑。
2. **gamestate 访问断言（`0x7612E0` 内 6 处，已内联）**
   - 字符串 `_ThreadForbidCount == 0 && "Current thread is forbidden to access gamestate"` RVA `0x279E0C0`，全引擎 6529 处引用。
   - UpdateUnits 中的引用点：`0x76188D`、`0x7619E8`、`0x761B35`、`0x761C5F`、`0x761DDC`、`0x761EED`。
   - 判定：`mov rax, gs:[0x58]` → `rdi = [rax + r13*8]`（`r13` 来自 TLS 索引全局 VA `0x1436A4458`，`0x7617A6` 处加载）→ `cmp dword ptr [r15 + rdi], 0`（`r15 = 0x10`，`0x761792`）。
   - 即 `_ThreadForbidCount` 位于线程 TLS 块 **+0x10**；非 0 时走断言失败路径（`call 0x1425550C0` 后 `int3`，如 `0x7618A5`）。
   - 同一块 `+0x20E8`（`r12`）是初始化标志：为 0 时 `call 0x1425AA9F0` 惰性初始化（`0x761851`）。

### 对并行化的含义
- 要在 `0x1EFB02` 的国家循环上做并行，必须避开两重检查：一是 `0x1EEBB0` 的主线程断言（它整个函数都应在主线程跑，说明不能简单把 `0x1EEBB0` 丢到 worker）；二是 `UpdateUnits` 里的 `_ThreadForbidCount==0`（TLS+0x10）——worker 若按引擎约定设置 forbid 计数会被这些断言打断。
- 下一步应先做 `0x7612E0` 的共享状态依赖分析（哪些写入是 per-country、哪些写全局装备池/统计），再决定是拆循环+影子归约，还是换更低风险的热点。

## 0x7612E0 共享写入分析（2026-12-27）

> **复核更正（2026-12-27 二轮）**：本节的原始记录（704 条指令 / 69 栈 + 5 country 字段写 + 15 集合写 + 13 全局写 + 3 虚调用）存在系统性偏差，系早期反汇编起始偏移/对齐错误所致。以下为精确重扫结论，**以此为准**。

对 `UpdateUnits`（`.pdata` 精确边界 `0x7612E0..0x761F66`，3206 B）用 capstone 重扫：**共 95 个 call，全部为直接调用（`call rel32`），0 个间接调用（无 `call [reg+disp]`）**。

### 精确结论：UpdateUnits 本身不写任何共享池

- **所有非 RIP 相对的内存写，全部是栈局部**（`[rbp+..]`/`[rsp+..]`，线程私有）。
- **唯一全局写 = 4 处断言缓存字节**：`0x76167e`、`0x761700`、`0x761a53`、`0x761e59`、`0x761e59` 附近，`mov byte ptr [rip+0x2c8xxxx], al`，写入值来自断言处理器返回值（幂等，非游戏状态）。
- 之前记的 `[rbx+0x1328/0x132C/0x1330/0x1334]` 实为**读**（`mov r8d,[r14+..]` + `test`，是断言/日志检查，非写），且基址是 `r14` 非 `rbx`。
- 之前记的"15 处 per-country 集合写"不复存在。

### 关于"3 个虚调用槽位"的澄清（第二项障碍也不成立）

- 之前记的虚调用点 `0x76136F/0x761510/0x761489/0x761776/0x761E1C` 反汇编后均**不是虚调用**，且多数落在非指令边界的 SIMD 数据字节上。
- 精确扫描：UpdateUnits 内 `disp==0x90` 与 `disp==0xF8` 的内存访问**一次都没有**；`disp==0x10` 有 7 处，均为 `[rbx+0x10]`/`[r15+0x10]` 的**链表节点数据指针读写**（`mov rax,[rbx+0x10]` 取节点数据、`cmp r8,[rbx+0x10]` 链表查找、`[rbx+8]` 为 next 指针），不是 vtable 调用。
- `rbx` 是遍历 `[r14+0x4e0]` 容器的迭代器（`mov rdi,[r14+0x4e0]; mov rbx,[rdi]`），`+0x10` 是节点数据指针字段，其指向对象的 `+0x60` 被读、`+0x18` 被读——均只读不写。

### 最终定论（替代原"决策"一节）

`UpdateUnits` 及 hourly 父函数 `0x1EEBB0` 在当前反汇编证据下：
1. **不含跨国家同步协议**（`+0x2B4` 误判已撤销）；
2. **不含虚调用**（`+0x10/+0x90/+0xF8` 误判已撤销）；
3. **本体几乎零共享写**（仅栈 + 4 处幂等断言缓存字节）。

即 `UpdateUnits` 是近乎纯函数式的 per-country 更新，直接拆 `0x1EFB02` 国家循环做并行的**共享写风险极低**。剩余需在动工前确认的唯一事项：`UpdateUnits` 内部 95 个直接调用里，个别业务子函数（`0x707200`/`0x714dc0`/`0x740b10`/`0xc09f10` 等）是否会写跨国家的共享统计池——这是唯一仍需审计的点。

### 纠正：`country+0x2B4` 全局同步点是误判（2026-12-27 复核）

上一版记录里的"`0x761E1F: cmp dword ptr [rbx+0x2B4], 0` → SRW 等待循环"经本轮精确复核**不成立**，予以撤销。证据如下：

1. **`UpdateUnits`（`0x7612E0`）的对象基址是 `r14`，不是 `rbx`**，且全函数无任何 `+0x2B4` 字段访问。其真实字段偏移为 `0x4a8/0x4b4/0x4c0/0x4cc/0x1328/0x132c/0x1330/0x1334/0x1370/0x1488/0x14f0/0x1504/0x15a8/0x15b0/0x15d0/0x15d8/0x15e4/0x15f0` 等（含此前记的 `+0x2B4` 实为 `+0x14f0`/`+0x1504`/`+0x15e4` 一类偏移的误记）。
2. **全二进制仅一处 `disp==0x2B4`**：`0x85e32: lea rax,[rsp+0x2B4]`，是函数 `0x839b0` 的栈局部，与 country 无关。
3. `0x761E1F` 实为 `mov rcx,rsi`；`0x761F30` 实为 `lea rcx,[rip+...]` + `call 0x254f260`（profiler 辅助，`0x254xxxxx` 区段），**不是** SRW 等待。
4. **`UpdateUnits` 与 hourly 父函数 `0x1EEBB0` 的全部 call 目标均不含任何 SRW/条件变量封装函数**（`0x25aaa00/0x25aaa3c/0x25aaaa8/0x25ae0c8` 等）。调用目标仅 `0x254xxxxx`（profiler/断言）、`0x25721d0/0x25722f0/0x25a89f0`（TLS/工具）及少量业务子函数（`0x707200/0x714dc0/0x740b10/0xc09f10`）。

**关于 SRW 封装函数本身的澄清**（前记录把它们混为同步辅助，方向对但归因错）：
- `0x25aaa00`/`0x25aaa3c`/`0x25aaaa8` 确为引擎的 SRW 锁封装（内部 `ff15` 调用 `AcquireSRWLockExclusive`/`ReleaseSRWLockExclusive`/`SleepConditionVariableSRW`）。
- 但它们被大量小函数（`0x1000`/`0x1140`/`0x1200`/`0x2470`/`0x288d0`/`0x2f740` …）成对调用——这是编译器为对象类型生成的 lock/unlock 包装，属引擎并行框架的通用原语，**与 UpdateUnits 的 per-country 循环无直接关系**。
- `0x25AA970` 实为 SIMD 内存填充/比较工具（`pcmpeqq/psubq/movdqu`），非同步函数。

**结论**：UpdateUnits 及 hourly 父函数在当前反汇编证据下**不含跨国家同步协议**，此前的"全局等待"障碍解除。

## 下一步

原先排定的三项障碍中，前两项（`+0x2B4` 同步、3 个虚调用）均已证伪。剩余唯一待确认事项：

1. **审计 UpdateUnits 内部 95 个直接调用的业务子函数**（重点 `0x707200`/`0x714dc0`/`0x740b10`/`0xc09f10`）是否会写跨国家的共享统计池/装备池。
2. 确认干净后写第一个并行原型：只替换 `0x1EFB02` 国家循环，保留串行回退 + 逐字节对拍。

---

## gamestate.hourly 真实调用图重扫（2026-12-27 三轮）

> **背景**：前两轮对 `0x7612E0`（"UpdateUnits"）的分析建立在错误边界上（`.pdata` 的 SEH 范围 ≠ 函数）。本轮从真正的 `gamestate.hourly`（`0x1f55f0`）出发重扫。

### 真实函数边界（`.pdata` 校准）

| 函数 | 真实边界 | 大小 | profiler 标记 |
|---|---:|---:|---|
| `gamestate.hourly` | `0x1f55f0 .. 0x1f68d2` | 4834 B | `gamestate.hourly` ✅ |
| per-country hourly 更新 | `0x746620`（独立函数，序言 `mov [rsp+8],rbx`） | ~1900 B | 无 |
| 大函数（unit 更新核心） | `0x74f4b0 .. 0x754339` | 20105 B | 无 |

### 关键结论：真正的国家循环在 `gamestate.hourly` 体内

`gamestate.hourly` 函数体末尾（`0x1f66a5..0x1f66de`）有一个**串行的 per-country 循环**：

```
0x1f66a5  mov ebx, 1                ; i = 1（跳过 index 0）
0x1f66aa  cmp [rsi+0x31c], ebx      ; rsi = gamestate，[rsi+0x31c] = 国家数
0x1f66b0  jle 0x1f66e0              ; <= 1 则跳过
0x1f66c0  mov rcx, [rsi+0x310]      ; 国家数组
0x1f66c9  mov rcx, [rcx+rdi]        ; country = arr[i]
0x1f66cd  call 0x746620             ; 对每个国家调用（rcx=country, edx=flag）
0x1f66d2  inc ebx
0x1f66d4  lea rdi, [rdi+8]
0x1f66d8  cmp ebx, [rsi+0x31c]
0x1f66de  jl  0x1f66c0
```

**这才是并行化的真正目标**——之前的 `0x1EFB02`/`0x7612E0` 都是误判。

### per-country 函数 `0x746620` 内部（按 flag 位分流）

`0x746620` 根据 `edx`（flag）的位分流调用：
- bit 0 (`test dl,1`) → `call 0x75dca0`
- bit 6 (`shr eax,6; test al,1`) → `call 0x752680`（即 20105 B 大函数 `0x74f4b0` 内部点）
- bit 1 (`shr eax,1`) → profiler 块 + `call 0x721f00`、`0xee57c0`、`0x5a48b0`、`0x5a0180` 等

### gamestate.hourly 直接调用（42 个去重后，>500B 的重点子函数）

| 函数 | 大小 | 说明 |
|---|---:|---|
| `0x128680` | 7412 B | 资源/文件加载器（标记 `.dds;.gfx;.gui;.txt;.yml`），非游戏逻辑 |
| `0xf47df0` | 8853 B | 待审计 |
| `0xfa2670` | 5329 B | 待审计 |
| `0xc3a2d0` | 1878 B | 待审计 |
| `0x2554b00` | 1404 B | profiler/日志辅助 |
| `0xc0a530` | 1417 B | 待审计 |
| `0xc120e0` | 1280 B | 待审计 |

### 下一步

1. 审计 `0x746620` 及其子函数（`0x75dca0`/`0x752680`/`0x721f00` 等）是否写跨国家共享池。
2. 若干净，并行化目标锁定为 `0x1f66a5` 国家循环（比之前误判的 `0x1EFB02` 更准确）。

---

## 入口对齐工具 v2 —— .pdata 真实入口识别（2026-12-27）

### 核心认知（推翻此前多轮误判）

此前对 `0x7612E0`"是 SEH 范围、3206 字节是假边界"的结论**是错的**，根源是早期脚本把 RVA 当文件偏移用了错误切片。

**真相**：
- `0x7612E0` 是 **UpdateUnits 的真实函数入口**，标准序言 `mov [rsp+8],rcx; push rbp...push r15; sub rsp,0x88`，前导 6 个 int3 填充。
- `.pdata` 的 **begin 大多对齐可信**；但 **end 常落在指令中间**（如 `0x761F66` 落在 `cmp byte [rip+..],r13b` 指令第 7 字节）。
- 大量 `.pdata` 条目是 **SEH 范围**（`__try/__except`），begin 落在指令中间，非真实函数入口。

### 工具方法（纯字节判定，秒级）

判据：
1. **指令边界**：`rva-1` 处字节是 `int3(0xCC)` 或 `ret(0xC3)` → 是函数边界；
2. **序言特征**：`rva` 处首字节是 `push`/`sub rsp`/`mov [rsp+..]`/`endbr64` → 是函数序言。

### 结果

| 指标 | 值 |
|---|---:|
| `.pdata` 总条目 | 141024 |
| **对齐入口（真实函数）** | **107765** |
| 错位（SEH 范围/指令中段） | 33256 |
| int3 填充块 | 205601 |
| 错位恢复（int3 找回） | 3 |

**结论：约 23.6% 的 `.pdata` 条目是 SEH 范围而非真实函数入口。**

### 关键地址最终判定

| 地址 | 判定 |
|---|---|
| `0x7612E0` | ✅ UpdateUnits 真入口 |
| `0x1F55F0` | ✅ gamestate.hourly 真入口 |
| `0x761F70` | ✅ 真函数（前导 int3） |
| `0x761F80` / `0x762011` / `0x746620` / `0xF49700` / `0xFA2B00` | ❌ 指令中段（SEH 伪边界） |

### 产出

- `research/align_entries.py`：入口对齐工具（纯字节 + numpy + bisect，秒级）
- `research/entry_points.json`：真实入口 → 边界映射（9 万+ 入口）

### 对并行化的意义

此前"UpdateUnits 是 3206 字节 SEH 范围"的误判导致多轮共享写/虚调用分析作废。现在明确：
- `0x7612E0`（UpdateUnits）是真实函数，`.pdata` 记的 3206 字节**偏小**（真实终点跨过 `0x761F66`）。
- 后续共享写分析应以 **begin 对齐的入口 + 线性解码到 ret** 为准，而非 `.pdata` 的 end。
