# 上游 L4D2 RTX 在 Arc B580 上的兼容性审查

## 审查范围与结论

本次在独立工作树 `research/l4d2-rtx-b580` 审查，没有修改 GF 的运行代码。完整克隆的上游源码位于 `/workspace/l4d2-rtx-upstream`，提交 `1fc8ded63a8491e9c1972eb2940d6cebbc20ad9e`（`develop`，2026-07-26），含 `deps/toml11` 及其递归子模块。定制的 `dxvk-remix` 源码位于 `/workspace/l4d2-dxvk-remix-upstream`，分支 `game/l4d2_rebase1`，提交 `b73eb23053aa50d3787b0c6c8b4b8ae49962880e`（2026-07-23）。这些目录是本机研究副本，不纳入 GF Git 历史。

**代码审查没有发现 Intel 厂商 ID 硬拒绝。** 定制 Remix 源码有非 NVIDIA 的低画质和 Ray Query 默认路径，且包含 XeSS 后端。因此在 B580 上尝试上游原始光追基线有技术依据。**尚不能宣称运行成功**：上游 `rtx.conf` 未提供 Intel 专用配置，Remix 的默认上采样器仍是 DLSS；打包的 64 位 runtime 及 Bridge 尚未在这套组合上实机验证。GF 以另一套 runtime 完成的 B580 最小 RT 图像，只证明 GPU 能执行该类工作，不证明上游游戏包能正常运行。

## 启动链和与 GF 的关系

上游使用 `bin/winmm.dll`/dxwrapper 加载 x86 `l4d2-rtx.dll`，`bin/d3d9.dll` 是 x86 Remix 客户端，`.trex/NvRemixBridge.exe` 与打包的 `d3d9_runtime.zip` 中 runtime 是 x64。`src_installer/installer.cpp` 还把 base remix mod 视作游戏正常运行的必要资源。`assets/run-l4d2-rtx.bat` 提供固定启动参数。构建工作流用 Win32 编译 Mod，并在打包时解开 runtime ZIP。单独克隆源码不等于可直接安装的成品。

这条链会占用与 LDB/GF 相同的 `bin/d3d9.dll` 入口，且启用上游自己的 Bridge。测试时必须隔离两套文件；直接混装无法判断是上游兼容性、DLL 冲突还是 GF 干扰。首次验收目标应为上游原始画面，不同时加入 GF 的光追重建或插帧。下述测试工具通过临时移开现有文件、测试后恢复来隔离组合，无需再复制一整份游戏。

## B580 相关项

| 项目 | 代码证据 | 判断 |
| --- | --- | --- |
| GPU 厂商准入 | 定制 runtime `src/dxvk/dxvk_adapter.h` 将 Intel 识别为 `0x8086`；`dxvk_device_filter.cpp` 没有 NVIDIA 白名单；驱动最低版本检查在 `dxvk_adapter.cpp` 只对 NVIDIA 执行 | 未见 B580 硬拒绝 |
| Vulkan 能力 | `dxvk_extensions.h` 将 `VK_KHR_acceleration_structure`、`VK_KHR_ray_query`、`VK_KHR_ray_tracing_pipeline`、`VK_KHR_buffer_device_address` 等列为 Required；缺失时 `dxvk_adapter.cpp` 会中止设备创建 | 必须以 B580 实机 `remix-dxvk.log` 核验，不能凭厂商推断 |
| 光追路径 | `rtx_options.cpp` 对非 NVIDIA 选择 Low 与 Ray Query；`rtx.useRTXDI = True` 是直接光算法开关 | 存在跨厂商路径，但完整场景质量与性能未验证 |
| NVIDIA 专有功能 | `rtx_nrc_context.cpp` 对非 NVIDIA 停用 NRC；DLSS、Ray Reconstruction、DLFG、Reflex 依赖各自硬件/驱动接口 | B580 基线应关闭这些功能；不能把初始化失败当作核心 RT 失败 |
| 默认上采样 | `rtx_options.h` 默认 `upscalerType = DLSS`、`enableRayReconstruction = true`、`dlssPreset = On`；上游 `assets/rtx.conf` 未覆盖这些选项。源码同时提供 XeSS、TAAU 与 NIS | 这是首轮 B580 配置风险；需显式改为非 DLSS 路径并验证实际生效 |
| CPU 性能 | 上游 README 与 `main_module.cpp` 强制 `mat_queue_mode=0`、`mat_softwareskin=1`，并关闭部分线程化路径 | 接受这条基线可降低移植变量，但 FPS 不可借此预测 |
| 定制 runtime | README 指向 `xoxor4d/dxvk-remix` 的游戏分支；仓库带有约 201 MiB 的 x64 runtime DLL ZIP，其内部文件时间为 2026-07-24 | 普通官方 DXVK 或 GF 当前 runtime 不能直接等价替换 |

## 2026-11-25 游戏 DLL 静态核对

使用用户此前提供的 `client.dll`、`engine.dll`、`studiorender.dll`、`materialsystem.dll`、`shaderapidx9.dll`，把 `src/game/l4d2.cpp` 中启用的 57 条特征码按字节和通配符扫描文件。可检查的 **51 条全部恰好命中一次**：client 23、engine 23、shaderapidx9 4、studiorender 1。没有提供 `server.dll`，其 6 条未核。`materialsystem.dll` 未被这些特征码直接扫描。DLL SHA256 与逐项结果见同目录的 `l4d2-rtx-b580-patterns.json`。官方发布标签 `v1.2.0-1` 指向 `90310d9b738a39560b386425dd493ef5d07bbde6`；它与已扫描的 `develop` 提交在 `src/game/l4d2.cpp` 及两个主要渲染 Hook 模块上没有差异，因此此项静态结果也适用于发布包对应源码。

这项检查比版本日期推断更强，但仍只是**磁盘文件的静态特征码检查**。它没有验证加载后的相对地址、结构体布局、vtable 槽位、实际 hook 安装、Mod 初始化、地图加载或画面。特征码虽全部唯一，仍可能因语义变化而指向功能不再相同的代码。上游 `l4d2.cpp` 在缺失特征码时记录数量但仍进入模块注册，因此不能把启动日志有输出当作所有 Hook 安全。当前上游源码和随仓库 runtime 均早于 11 月游戏更新。

## 后续一次实机试验的判定点

1. 在隔离目录安装**完整的同一上游版本**：x86 Mod、x86 D3D9 客户端、x64 Bridge/runtime、配置和 base remix mod。核对启动时实际加载的 DLL 路径与版本。
2. 用独立配置禁用 DLSS/Ray Reconstruction/DLFG/Reflex，优先使用 XeSS 或 TAAU；保留低画质和 Ray Query。核对日志的最终选项，而不只看配置文件。
3. 一次运行收集 `remix-dxvk.log`、Bridge/Mod 日志和一张进入地图的真实画面。先确认设备创建、Remix API、地图加载、静态世界和动态模型；再判断是否为 B580 驱动能力问题或内容问题。

当前最不确定的是 runtime 实际设备创建和默认 DLSS 关闭后是否能出图；已核的 Hook 特征码不应再被当作本轮的首要障碍。未在此云环境运行 Windows 游戏或 B580 实机测试。

## 2026-12-01 首次实机结果与隔离修正

首轮 `rtx-b580-20261201-080418.zip` 只有配置和报告，`copiedLogs=[]`，退出码为 `0xE04C3441`。随后提供的同次 Bridge 会话 `496bc6f3-23fe-4a70-a522-123723212a00.zip` 说明实际运行的是 **LDB 1.3.5** x86 客户端和 `L4D2Bridge64.exe`，Host 装载 `bin/.l4d2bridge/d3d9vk_x64.dll`；这不是上游 Remix Bridge/runtime 的初始化证据。游戏可到主菜单，但进图时 x86 客户端发生未处理的 `0xE06D7363` C++ 异常，堆栈落在 `l4d2-rtx.dll`，LDB 异常处理器再以 `0xE04C3441` 终止进程。Host 的设备创建成功只属于 LDB/DXVK，不证明上游 RTX 支持或拒绝 B580。

上游发布 DLL 的偏移 `0xA861C` 对应 `shaderapi_ptr` 特征码查询；异常发生于 Mod 等待渲染模块约 30 秒后。游戏当前的 `shaderapivk.dll` 导入 `DXVK_D3D9.DLL`，而 Mod 代码固定等待 `shaderapidx9.dll` 并扫描它。因此最强解释是测试仍走 Vulkan ShaderAPI/LDB，而 Mod 走 DX9 ShaderAPI 路径；异常信息文本未收集，不能把根因说成已完全证明。`l4d2-rtx.dll` 本身早于 11 月游戏更新，其他运行期 Hook 问题仍须在隔离后排查。

测试工具原先只移开 `bin/.trex` 等路径，遗漏 `bin/dxvk_d3d9.dll` 与 `bin/.l4d2bridge`；并且没有创建上游 Mod 写 `rtx_comp/logfile.txt` 所需的父目录，导致日志空缺。新版在同盘备份这两处 LDB 路径，检查上游 x86 客户端 SHA，创建日志目录，并记录实际加载的 `shaderapidx9.dll`/`shaderapivk.dll`、D3D9 DLL 与 Bridge 进程。当前 `materialsystem.dll` 的普通 UI 分支只检查 `-vulkan`；其 gamepad UI 分支才检查 `-dx9`。因此测试启动用 `-gamepadui -dx9` 明确选择 DX9 ShaderAPI，菜单样式可能变化。只有观察到 `NvRemixBridge.exe` 和 DX9 ShaderAPI，才进入 B580 上游光追能力判定。

第二轮 `rtx-b580-20261201-085056.zip` 已进入真正的上游链路：Mod 日志显示 `Using shader api: shaderapidx9`、60/60 个特征码命中，Bridge32/64 版本均为 `remix-main+16c15e82`，Host 从 `bin/.trex/d3d9.dll` 装载定制 runtime 并成功创建设备。Runtime 识别 B580，启用 `VK_KHR_acceleration_structure`、`VK_KHR_ray_query`、`VK_KHR_ray_tracing_pipeline`，选择非 NVIDIA 的 Ray Query 路径，创建 1920×1200 swapchain；TAAU、禁用 DLFG/Ray Reconstruction 的设置生效。NRC 缺少 NVIDIA 专有扩展，日志随后注明不支持；NGX 不可用与本轮显式关闭的 NVIDIA 功能一致。这证明硬件/驱动没有在上游初始化阶段被拒绝，**还没有进入地图或得到有效 RT 帧**。

本轮停在主菜单加载页约 5 分钟。Runtime 于 `00:45:01` 尝试对游戏窗口建立 `UWM_REMIX_BRIDGE_REGISTER_THREADPROC_MSG` 消息通道，之后每 5 秒超时；直到 `00:50:40` 游戏退出时才建立。该握手依赖游戏窗口线程处理消息，超时本身不确定是根因还是窗口线程阻塞的后果。Mod 日志最后停在 Steam 配置目录输出，同时有 `L4D2Visual`、`L4D2DangoMusic` 和 `Left4Neko` 等外部 Hook；`-gamepadui` 也是相对上次新增的变量。退出码 `0xCFFFFFFF` 发生于用户主动结束进程后，不应被解释为 B580 设备异常。测试工具的模块采样因把 `ProcessModuleCollection` 当单个对象而报 `ModuleName` 属性错误；Bridge 和 Mod 自身日志已足以确认本轮实际链路，采样迭代需要修正。

用户随后确认本机 `left4dead2.exe` 已被修改。上游兼容包不含游戏 EXE，脚本只启动现有 EXE，因此前述结果是**上游 Remix 渲染链运行在用户改版游戏上**，不是原版游戏的兼容性基线。改版 EXE 不必然阻止 DX9/Remix；本轮已证明设备和 Hook 初始化可以通过。但它可能改变菜单、消息循环或 Steam 启动行为，不能从当前日志单独排除。后续结果报告会包含该 EXE 的 SHA-256、大小和文件版本，方便绑定实验对象；不自动替换用户的 EXE。

## 可复现的首次测试工具

[B580 上游基线测试引导包](../../downloads/rtx-b580-upstream-baseline.zip) 内含一个启动 CMD、一个异常恢复 CMD 和 PowerShell 脚本。它从官方发布地址下载 `L4D2-Remix-CompatibilityMod-1.2.0.zip`（SHA256 `4e7ed77a68f5af3ab8f7210b2be1e5cdfb4c0ecc247c333d802f7fd1dc48ffaa`），再下载 base mod 提交 `723bfb0f129a76c2a916444cf6e56dc3e082d288`（ZIP SHA256 `7c3f74968afccdfcac8e180bac8b3f827f9db38d4d4fc8be3757f2135d3a43a5`）。校验和解包均先于游戏目录改动。两份上游归档已经在云端逐文件通过 ZIP 完整性检查。

发布 ZIP 中的 x86 `bin/d3d9.dll` SHA256 为 `566e8d255df59beded739dbec381a4cf8fd1ed86da9080e01c03e49651077055`，x64 `.trex/d3d9.dll` 为 `9c099dcf0bd6eba4fbba50958cd08865cb752a60f73aa095121292633e7bef23`；它们与上游源码仓库携带的对应二进制逐字节一致。测试工具使用发布包原件，不混搭 GF 的 Bridge/runtime。

首次配置使用低画质、Ray Query 自动路径、ReSTIR GI 和 TAAU；明确停用 DLSS、Ray Reconstruction、DLFG 与 Reflex。定制 runtime 的 `user.conf` 配置层高于 `rtx.conf`，故脚本也临时隔离旧 `user.conf`，并为子进程设置关键环境变量。脚本将原游戏文件、旧 Remix mods、LDB 客户端/Host 目录和日志目录移到同盘备份，以 `-gamepadui -dx9` 启动，游戏退出后收集新日志、实际加载模块、Bridge 进程、GPU 驱动信息、游戏 DLL 哈希与进程退出码，生成一个结果 ZIP，然后恢复原文件。中途关闭脚本时可用包内恢复 CMD。Windows CI 验证下载、校验、解包、文件架构、模拟日志打包和安装恢复；**不替代 B580 实机画面验收**。
