LDB 1.3.5 + L4D2 RTX Remix / Arc B580 着色器与 GPU 稳定性实验

目标：在已验证的 LDB + Remix 传输链上，检查游戏画面黑屏和 VK_ERROR_DEVICE_LOST。此版将像素着色器能力从 2.0 调为 3.0，并将间接光照从 ReSTIR GI 调为较轻的 Importance Sampled；开启 Host 着色器创建诊断。它们是待验证的修正，不代表问题已解决。FG 不参与实验。

1. 将本 ZIP 解压到至少有 5 GB 可用空间的位置。完全关闭游戏、L4D2Bridge64、NvRemixBridge；Steam 可保持运行。优先将本包单独解压，不要与上一个测试包混用。
2. 运行 Start-B580-LDB-RTX-Test.cmd。若未找到游戏，输入包含 left4dead2.exe 的目录。脚本下载并核验 LDB v1.3.5、上游 L4D2 RTX v1.2.0-1 和 base mod，临时安装、运行游戏。
3. 启动使用 -gamepadui -dx9，菜单可能变化。进入上次已经加载成功的 c1m1_hotel 地图，观察世界画面是否仍为黑色，以及是否继续出现设备丢失或 Lock 错误。出现错误或卡住可关闭游戏。等待命令窗口生成 results/rtx-ldb-b580-*.zip 并恢复原文件，将这一个 ZIP 上传。

脚本不替换你现有的 left4dead2.exe，报告记录它的哈希、版本及大地址空间标志。它会临时备份并恢复游戏目录内的原 Bridge、Mod、配置和相关代理 DLL。若脚本异常中断，先关闭游戏和 Bridge，再运行 Recover-B580-LDB-RTX-Test.cmd。恢复前原文件位于游戏目录 .b580-rtx-test-backup。

结果 ZIP 会包含 Host 着色器创建返回码、有效 dxvk.conf 和本次会话日志；较大诊断日志只取末尾。诊断会增加运行开销，勿用本包测帧数。判定成功至少需要进图后可见世界画面、持续运行且没有 VK_ERROR_DEVICE_LOST。
