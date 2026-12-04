# B580：LDB 作为 RTX Remix Bridge 的首次闭环实验

## 已知依据

2026-12-01 的上游单独测试证明：上游 `l4d2-rtx` Mod 在用户改版游戏里识别全部 60 个特征码；定制 Remix runtime 在 Intel Arc B580 上创建 Vulkan/D3D9 设备并选择 Ray Query。进入自定义地图 `tgxl` 后游戏报告可用内存不足，尚无有效地图光追帧。

LDB v1.3.5 的 x86 Client 导出 `remixapi_InitializeLibrary`、`remixapi_RegisterCallbacks`；上游 Mod 通过 `GetModuleHandleA("d3d9.dll")` 查找这两个函数。因此 Client 在 DX9 模式下必须以 `bin/d3d9.dll` 加载。LDB Host 的非 vanilla 路径会从 Host 程序目录加载 `d3d9.dll`，并在 `exposeRemixApi=True` 时初始化 Remix API。定制 runtime 与相邻依赖必须和 LDB Host 一起部署在 `bin/.l4d2bridge`，不能只把 `.trex` 留在旧位置。

LDB 当前的 learned-aggressive page block 保留/恢复策略在 `server.useVanillaDxvk=False` 时被源码守卫禁用。首轮显式设为 `keep`。这不是 LDB 地址空间优化已与 Remix 后端兼容的证据；若首轮协议成功，再实现并验证该后端的安全回收与恢复。

## 单次实验

[实验引导包](../../downloads/rtx-b580-ldb-remix-test.zip) 固定校验上游 Mod v1.2.0-1、base mod 提交 `723bfb0f` 和 LDB v1.3.5 的发布 ZIP。脚本在同盘备份原文件后临时安装：上游 Mod 与 base mod、LDB x86 Client（命名为 `bin/d3d9.dll`）、LDB x64 Host、上游定制 Remix runtime。Host 配置显式设定 `server.useVanillaDxvk=False`、`exposeRemixApi=True`、`client.pageBlockRetentionPolicy=keep`，关闭独立 presenter；Remix 使用 B580 的 TAAU/Ray Query 基线，禁用 FG。运行 `-gamepadui -dx9` 以进入 Mod 所需的 DX9 ShaderAPI。

结果 ZIP 汇总 Mod、Remix 与 LDB 日志、进程峰值内存、游戏 EXE 的哈希和大地址空间标志。脚本不替换游戏 EXE，退出后恢复原文件。验收顺序：LDB Client/Host 身份 → Host 装载指定 Remix runtime → Remix API 初始化 → B580 设备 → 进图 → 可见光追画面。任一阶段失败都必须以日志定位；首次通过设备初始化不能直接判为闭环成功。

## 2026-12-03 着色器与设备丢失对照

第一次 `tgxl` 进图后游戏因模型动态顶点容量报错退出。随后 `c1m1_hotel` 进入地图，但世界黑屏、HUD 可见；游戏侧记录 5,945 次像素着色器加载失败。Remix 在 23:01:59 报 `VK_ERROR_DEVICE_LOST`，LDB Client 在 23:02:03 的顶点缓冲区 Lock 才收到 `command-aborted`，因此 Lock 是后续故障。

[着色器诊断包](../../downloads/rtx-b580-ldb-remix-shader-diagnostic.zip) 保留 LDB、RTX Mod 和 Remix runtime 的固定版本；尝试将 PS 能力从 2.0 改为 3.0、间接光照从 ReSTIR GI 改为较轻的 Importance Sampled，并开启现成的 Host `SHADER_CREATE` 返回码记录。结果同时保存有效的 `dxvk.conf`、Host 诊断日志和本次会话日志。观察黑屏是否消失、Host `CreatePixelShader` 是否失败、是否仍出现 `VK_ERROR_DEVICE_LOST`。这些配置是可回滚对照，尚非确认修复。

第二轮 `c1m1_hotel` 结果：PS 3.0 已生效，前轮 5,945 次像素着色器加载失败降为 0；用户确认世界画面依旧全黑。因此像素着色器加载警告不是黑屏的充分解释。所保留的 Host 诊断日志末尾有 2,279 次着色器创建，返回码均为成功；完整日志因容量限制未打包，因此不能推断全部创建均成功。Remix 启动 Ray Query 后约 2 秒仍报 `VK_ERROR_DEVICE_LOST`，随后 Client Lock 收到 `command-aborted`。原包虽写入 `rtx.integrateIndirectMode=0`，但 `graphicsPreset=Low` 在 RTX Remix 源码中覆盖它并强制 ReSTIR GI，日志也证实实际运行 ReSTIR。第一轮 GPU 负载减轻试验因此没有生效。

[GPU 基线包](../../downloads/rtx-b580-ldb-remix-gpu-baseline.zip) 临时隔离可找到的 `L4D2Visual*.dll/asi` 插件，排除它的相机 Hook 与 RTX 冲突；改用 Custom 预设并指定 Importance Sampled、最多两次反弹及 1280x720，同时关闭 Host 着色器诊断的额外开销。保留 PS 3.0。下一次实机必须先核对 Remix 日志确实显示 Importance Sampled、报告记录的插件隔离文件，再观察世界画面和设备丢失。

## 进图停滞的边界

`rtx-ldb-b580-20261203-103645.zip` 证实 PS 3.0、Custom 预设与 Importance Sampled 配置已被解析，`L4D2Visual.dll` 被临时隔离。LDB Host 仍成功加载 Remix，游戏在 10:30:56 UTC 把 1280x720 窗口重置为 1920x1200；重置完成。随后日志只到 10:31:21 的无效相机警告，直至 10:36:29 游戏进程被结束。游戏日志停在任务文件枚举之后，缺少前轮 `---- Host_NewGame ----`、`c1m1_hotel` 关卡记录；Remix 也没有前轮首帧出现的 `Integrate Indirect Mode ... activated`。本轮没有运行预定的地图光追负载，因此没有 `VK_ERROR_DEVICE_LOST` 并不能证明 GPU 故障已修复。相机警告在此前能进图的测试同样出现，不能单独作为原因。

[进图停滞诊断包](../../downloads/rtx-b580-ldb-map-hang-diagnostic.zip) 保留上轮配置和插件隔离，启动时直接请求 `+map c1m1_hotel`，每五秒记录是否见到 `Host_NewGame`、地图数据、光追分派及设备丢失。若三分钟仍无 `Host_NewGame`，自动保存游戏和 LDB Host 的线程信息及小型转储；用户结束游戏后合入单个结果 ZIP。此实验的首要判断是地图命令是否到达关卡建立；若仍卡住，转储用于区分游戏线程自锁、Bridge IPC 等待和 Host 后端等待。请求的 720p 可能被游戏重置，当前不把分辨率当作进图卡住的原因。

`rtx-ldb-b580-20261204-013822.zip` 显示直接 `+map` 后，Mod 日志在启动约十秒即停住，始终没有 `Host_NewGame` 或地图记录。LDB CreateDevice 成功；游戏线程 CPU 累计停在约 2.75 秒，Host 继续运行。Remix 窗口消息通道每五秒重试握手至进程退出；源码表明握手在独立工作线程进行，故重试是游戏窗口线程未处理消息的表现，不能单独认定为阻塞根因。没有 Ray Query 首帧或设备丢失。该轮游戏 x86 转储由 x64 PowerShell 写入，只包含 WOW64 外层上下文，缺少可定位游戏函数的 x86 栈，属于采集缺陷。与此前从菜单正常进入地图的流程相比，直接 `+map` 改变了启动顺序，故不能据此断定之前的加载卡住原因。

[手动进图线程对照包](../../downloads/rtx-b580-ldb-map-hang-control.zip) 撤销 `+map`，保留 `L4D2Visual` 插件以对照上轮隔离状态；PS 3.0 和 Custom/Importance Sampled 配置保持不变。采集器分别用 32 位与 64 位 PowerShell 写游戏和 Host 转储，并在 CI 中核对转储架构。游戏超过一分钟未响应时自动抓取；若游戏仍可响应但进图不前进，可在关闭游戏前运行 `Capture-B580-Hang.cmd` 手动抓取。下一次先判断能否完成 `Host_NewGame`，若不能再从 x86 栈定位具体等待点。
