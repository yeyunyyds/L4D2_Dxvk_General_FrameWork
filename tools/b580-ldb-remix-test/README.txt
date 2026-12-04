LDB 1.3.5 + L4D2 RTX Remix / Arc B580 进图停滞对照

目标：确定游戏是否执行到 Host_NewGame，并获取卡住时真正的 32 位游戏调用栈。上次用 +map 直接启动时游戏在约 10 秒内停在启动阶段，不能与正常菜单进图对照；上次转储也只保留了 WOW64 外层栈。本次恢复菜单内手动进图，保留 L4D2Visual 插件，其余 PS 3.0、Custom/Importance Sampled 设置不变。FG 不参与实验。

1. 将本 ZIP 解压到至少有 5 GB 可用空间的位置。完全关闭游戏、L4D2Bridge64、NvRemixBridge；Steam 可保持运行。优先将本包单独解压，不要与上一个测试包混用。
2. 运行 Start-B580-LDB-RTX-Test.cmd。若未找到游戏，输入包含 left4dead2.exe 的目录。脚本下载并核验 LDB v1.3.5、上游 L4D2 RTX v1.2.0-1 和 base mod，临时安装、运行游戏。
3. 启动使用 -gamepadui -dx9。像之前一样从菜单或控制台进入 c1m1_hotel。若进图卡住且游戏超过 60 秒不响应，脚本会自动保存线程诊断；如果没有自动保存，保持游戏运行，双击 Capture-B580-Hang.cmd，再关闭游戏。若正常进图，观察世界是否可见及是否发生 GPU 丢失，再关闭游戏。最后上传脚本生成的一个 results/rtx-ldb-b580-*.zip。

脚本不替换你现有的 left4dead2.exe，也不移动 L4D2Visual 插件。它会临时备份并恢复游戏目录内的原 Bridge、Mod、配置和相关代理 DLL。若脚本异常中断，先关闭游戏和 Bridge，再运行 Recover-B580-LDB-RTX-Test.cmd。原文件备份位于游戏目录 .b580-rtx-test-backup。

结果 ZIP 包含阶段时间线、有效配置及本次会话日志。卡住时还包含游戏 x86 与 Host x64 的小型线程转储（.dmp）；转储可能含进程内存片段，请在上传前按需检查。若单份转储超过 128 MB，脚本不会将其加入 ZIP，并在报告中记录大小。判定成功至少需要进图后可见世界画面、持续运行且没有 VK_ERROR_DEVICE_LOST。
