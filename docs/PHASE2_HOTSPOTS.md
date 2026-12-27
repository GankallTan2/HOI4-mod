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

对 `UpdateUnits`（3206 B，704 条指令）全部写内存指令做了归类（第一操作数为内存且非 cmp/test）。

### 写入目标分布
| 目标 | 数量 | 性质 |
|---|---:|---|
| 栈 `[rsp+..]` / `[rbp+..]`（含 `[rbp+0x67/0x6f]` 断言临时变量） | 69 | 线程私有 |
| `[rbx+0x1328]` / `[rbx+0x132C]` / `[rbx+0x1330]` | 5 | country 对象自身字段（per-country） |
| 指针间接 `[rax+rax]` / `[rax]` / `[rsi+8]` / `[rcx+8]` | 15 | per-country 集合/数组元素（国家所属单位/装备数组） |
| RIP 相对全局 | 13 | 见下 |

### RIP 相对全局写（13 处）
- 12 处落在 `0x33EDBB9` / `0x33EDBBA`（6 组，每组两个 assert 缓存字节），另 1 处在 `0x33EFC03` 于 `0x7616CC`。全部是断言宏的 per-site 结果缓存字节（写入值来自断言处理器返回值），不是游戏状态。
- 写入值每次相同（断言未触发路径下为真值），严格说是数据竞争但为幂等写；并行前建议确认其写入值是常量。

### 子调用（静态扫描全部 16 个被调函数）
| 被调函数 | 全局写 | 说明 |
|---|---|---|
| `0x2555E80`(705) | 1 处 `0x36A0028` | 懒初始化单例（全局指针 `rip+0x114A17D`，带锁只分配一次 0x48 字节） |
| `0x2573C60`(354) | 2 处 `0x36A21C8/9` | TLS scratch buffer 分配器（读 `gs:[0x58]`；`Buffers not initialized` 断言） |
| `0xDC3030`(621) | 3 处 `0x33F86AE`/`0x33FB502/3` | 断言缓存字节（`pTaskForce->GetFleet()` 等断言） |
| `0x716B40`(120) | 1 处 `0x33EFBF0` | 断言缓存（`_pPtr`） |
| `0x2612590`(904) / `0x2611EF0`(1645) | 0 | 无 call 的大叶子，对 `[rbx+0x278]`（数量 `[rbx+0x284]`）数组做批量内存/统计运算（疑似清零/拷贝/汇总） |
| `0x257D7D0`(320) / `0x109E600`(24) / `0x15BBAA0`(24) / `0x18E830`(50) / `0xC0BF10`(69) | 0 | 集合/工具小函数 |
| `0x25550C0` / `0x1EDD50` / `0x25AA9F0` | 0 | 断言处理器、gamestate 访问器、TLS 惰性初始化 |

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

### 另外三处虚调用（对象逻辑未审）
- `0x76136F` / `0x761510`: `call [rax+0xF8]`（两层循环内）
- `0x761489` / `0x761776`: `call [rax+0x90]`
- `0x761E1C`: `call [rax+0x10]`
- 均在遍历 per-country 集合时对元素调用虚方法；具体实现与是否写共享池尚未审计，是并行前必须确认的第三项。

### 决策（暂缓直接并行 0x1EFB02 国家循环）
目前证据不足以直接拆 `0x1EFB02` 循环：
1. 主路径看起来是 per-country（直接写仅 country 字段 + assert 缓存），子调用全局写都可归为一次性/TLS/断言缓存；
2. ~~存在 `[country+0x2B4] != 0` 的全局等待协议~~（已撤销，见上）——剩余障碍是 3 个未审的虚调用，可能触碰共享装备池/统计；
3. 引擎断言可通过：worker 默认 `_ThreadForbidCount`(TLS+0x10)=0，且 TLS 块标志(TLS+0x20E8) 为 0 时 `0x1425AA9F0` 会惰性初始化，所以断言不拦自定义 worker；`0x1EEBB0` 自身有主线程断言，只能钩循环体而不能把 `0x1EEBB0` 整个挪走。

下一步（按顺序）：
1. ~~查清 `country+0x2B4` 何时非 0（写点 xref）~~ 已完成：`+0x2B4` 为误判，UpdateUnits 无该字段、无跨国家同步协议；
2. 解析 3 个虚调用槽位的 vtable（+0x10/+0x90/+0xF8）对应类与方法，确认是否写共享池；
3. 两项都干净后再写第一个并行原型（只替换 `0x1EFB02` 循环，保留串行回退 + 逐字节对拍）。
