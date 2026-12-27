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
