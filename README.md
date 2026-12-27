# hoi4_mt — 钢铁雄心4 运行时多线程优化底座

非官方、开源、免费、非商业项目，与 Paradox Interactive 无关、未获其背书。
灵感来自 [TrueMultiThreadingStellaris](https://github.com/tom63001/TrueMultiThreadingStellaris) 的
"代理 DLL + 运行时挂钩"思路，但本项目是**独立编写、面向 HOI4 特定二进制版本**的实现。

> **当前版本 v0.3.0：框架底座 + 只读主线程采样分析器（含 x64 栈回溯包含式统计），仍不含任何引擎并行模块（0 个引擎钩子）。**
> 它不会修改游戏文件、不会解锁 DLC、不会绕过 DRM，也**不承诺任何帧率/速度提升**。
> 引擎函数的并行化属于 Phase 2，见 [docs/ROADMAP.md](docs/ROADMAP.md)。

## 目标版本

| 项目 | 值 |
|---|---|
| 游戏 | Hearts of Iron IV — Operation Postern v1.20.2.1 (build 27391996) |
| PE `TimeDateStamp` | `0x6B201DE4` (2026-12-14) |
| `SizeOfImage` | `0x038B5000` |
| 平台 | Windows x64 |
| 加载方式 | 游戏根目录 `version.dll` 代理（Win32 DLL 搜索顺序） |

指纹不匹配时（游戏更新、换版本、被其他进程加载）**不初始化、不挂钩，直接放行**，只保留 `version.dll` 转发。

## v0.3.0 已实现并验证

- `version.dll` 代理：完整转发系统 `version.dll` 的 17 个导出（A/W 全系列），已验证 `GetFileVersionInfoSizeW` 正常返回。
- 进程启动后延迟初始化线程（不在 `DllMain` 里做重活），写 `hoi4_mt.log`。
- PE 指纹校验（`TimeDateStamp + SizeOfImage`），命中才继续。
- `hoi4_mt.ini` 配置解析（WorkerThreads / Telemetry / TelemetryIntervalMs / Verbose）。
- 固定大小 worker 线程池（`ThreadPool`，`std::future` 派发）。
- 线程池自检：启动时派发 512 个任务并核对计数与结果和。
- x64 内联 detour 引擎（14 字节绝对间接跳转）：12+ 字节函数序言长度解码、拒绝分支/返回/未知指令、独立 trampoline、`FlushInstructionCache`；带单元测试。
- 可选只读遥测线程：工作集/私有字节/页文件/CPU 时间写日志。
- 只读主线程采样分析器（默认开启）：每 10ms 抓一次 RIP，按模块 RVA 聚合，周期性原子写入 `hoi4_mt_profile.csv`（叶子 RIP）与 `hoi4_mt_profile.csv_incl.csv`（RtlVirtualUnwind 栈回溯，包含式帧计数）；配合 `tools/profile_report.py` 映射到函数与 profiler 标记。
- 单元测试全部通过：`thread_pool`、`config`、`fingerprint`、`detour`。

## 安装

1. 完全退出游戏与 Paradox 启动器。
2. 把 `dist/version.dll` 与 `dist/hoi4_mt.ini` 复制到 `hoi4.exe` 同级目录（Steam → 管理 → 浏览本地文件）。
   - 游戏目录里若已有同名 `version.dll`（其他插件占用），不要覆盖。
3. 正常从 Steam 启动游戏。
4. 查看 `hoi4.exe` 同级目录下的 `hoi4_mt.log`，应出现：
   - `hoi4_mt 0.3.0 starting`
   - `TARGET: timestamp=0x6B201DE4 size_of_image=0x038B5000`
   - `worker_pool started threads=N`
   - `worker_pool self-test tasks=512 counter=512 sum_match=yes`
   - `sampler started main_tid=... -> hoi4_mt_profile.csv`
   - `engine parallel modules: none enabled in v0.3 (profiling build)`

卸载：删除 `version.dll`、`hoi4_mt.ini`、`hoi4_mt.log` 即可，无其他残留。

## 构建

需要 Visual Studio 2022/2026（MSVC x64 + Windows SDK 10.0.26100）。

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build.ps1
```

脚本会编译 `dist\version.dll`、`build\hoi4_mt_tests.exe` 并运行单元测试。
也可以使用 CMake（`cmake --preset` 或 `cmake -S . -B build -G Ninja`），见 `CMakeLists.txt`。

## 目录

```
src/dllmain.cpp        进程入口：延迟初始化、指纹门禁、worker 池、日志
src/proxy.cpp          version.dll 17 个导出的转发实现
src/detour.cpp         x64 内联 detour（长度解码 + trampoline）
src/thread_pool.*      worker 线程池
src/fingerprint.*      PE 指纹读取与匹配
src/config.*           INI 解析
src/telemetry.*        只读吞吐/内存采样线程
src/log.*              线程安全日志
tests/test_main.cpp    单元测试
config/hoi4_mt.ini     默认配置
docs/ROADMAP.md        Phase 1/2/3 路线图
scripts/build.ps1      一键构建
tools/target_info.py   读取 exe 指纹/版本
```

## 风险与注意

- **版本绑定**：只支持上述确切 `hoi4.exe`。游戏更新后本 DLL 会成为 0 钩子直通，不会崩，也没有加速。
- **反病毒误报**：`version.dll` 代理加载与运行时 `VirtualProtect` 改代码页，行为特征类似注入器，可能被安全软件拦截。
- **联机/铁人**：v0.1 不改任何模拟逻辑，不影响校验和；Phase 2 起每个引擎模块必须先通过确定性影子校验才允许启用，联机请只用严格模式。
- **安全审计**：请自行审查源码或用 `dumpbin /exports dist\version.dll` 核对导出表后再放入游戏目录。

## License

MIT，见 [LICENSE](LICENSE)。
