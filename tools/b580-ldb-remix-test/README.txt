LDB 1.3.5 + L4D2 RTX Remix / Arc B580 最小闭环实验

目标：验证上游 l4d2-rtx Mod 能否通过 LDB x86 Client / x64 Host 调用上游定制 Remix runtime。当前只验收协议、设备、进图和画面；LDB 的 learned-aggressive page block 回收在 Remix 后端下尚未启用，不能据此宣称已解决内存问题。FG 不参与本轮实验。

1. 将本 ZIP 解压到至少有 5 GB 可用空间的位置。完全关闭游戏、L4D2Bridge64、NvRemixBridge；Steam 可保持运行。优先将本包单独解压，不要与上一个测试包混用。
2. 运行 Start-B580-LDB-RTX-Test.cmd。若未找到游戏，输入包含 left4dead2.exe 的目录。脚本下载并核验 LDB v1.3.5、上游 L4D2 RTX v1.2.0-1 和 base mod，临时安装、运行游戏。
3. 启动使用 -gamepadui -dx9，菜单可能变化。先进入你上一轮使用的地图；只需观察是否进图及是否有可见光追画面。出现错误或卡住可关闭游戏。等待命令窗口生成 results/rtx-ldb-b580-*.zip 并恢复原文件，将这一个 ZIP 上传。

脚本不替换你现有的 left4dead2.exe，报告记录它的哈希、版本及大地址空间标志。它会临时备份并恢复游戏目录内的原 Bridge、Mod、配置和相关代理 DLL。若脚本异常中断，先关闭游戏和 Bridge，再运行 Recover-B580-LDB-RTX-Test.cmd。恢复前原文件位于游戏目录 .b580-rtx-test-backup。

判定成功至少需要结果日志同时显示 LDB Client/Host、Remix API 初始化、B580 上的 Remix runtime、游戏进图和可见画面。仅有 x64 设备创建不算成功。
