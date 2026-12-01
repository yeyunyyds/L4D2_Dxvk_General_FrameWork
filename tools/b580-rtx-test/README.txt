L4D2 RTX / Intel Arc B580 上游基线测试

1. 将本 ZIP 解压到至少有 5 GB 可用空间的位置。Steam 可以保持运行；先关闭 L4D2 和 Bridge。
2. 双击 Start-B580-RTX-Test.cmd。若游戏不在默认 Steam 目录，按提示输入含 left4dead2.exe 的游戏文件夹路径。
3. 等待下载、校验和启动。脚本会以 -gamepadui -dx9 启动以选择 DX9 ShaderAPI；这次菜单样式可能变化。进入地图后观察场景及人物是否显示，然后正常关闭游戏。脚本自动生成 results/rtx-b580-*.zip 并恢复原文件。上传该结果 ZIP；若能附一张进图截图更好。

若脚本窗口提前关闭，先退出游戏，再运行 Recover-B580-RTX-Test.cmd。恢复完成前，原文件保存在游戏目录的 .b580-rtx-test-backup。无需关闭 Steam。

工具固定下载官方 L4D2 RTX v1.2.0-1 与 base mod 提交 723bfb0f，先校验 SHA-256，再改动游戏目录。它使用当前游戏目录的 left4dead2.exe，不替换该 EXE；报告记录它的 SHA-256。工具保持上游 x86 客户端、x64 Bridge 和定制 Remix runtime 配套。本轮明确使用 TAAU、ReSTIR GI、低画质，并关闭 DLSS、Ray Reconstruction、DLFG 和 Reflex。原 LDB/GF 客户端与 Host 目录、旧 user.conf 及可能抢占加载顺序的 ReShade 代理 DLL 会备份并在测试后恢复。结果报告会记录实际加载的 ShaderAPI、D3D9 DLL 和 Bridge 进程。
