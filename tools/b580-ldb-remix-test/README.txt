LDB 1.3.5 + L4D2 RTX Remix / Arc B580 GPU 基线实验

目标：保留上轮已消除重复像素着色器加载警告的 PS 3.0，检查黑屏和 VK_ERROR_DEVICE_LOST。临时隔离可找到的 L4D2Visual 插件文件，排除它与 RTX 相机 Hook 的冲突；改用 Custom 预设以防 Low 预设覆盖间接光照设置，指定 Importance Sampled、最多两次反弹及 1280x720；关闭上轮高开销 Host 诊断。仍需实机确认设置和插件隔离是否生效。FG 不参与实验。

1. 将本 ZIP 解压到至少有 5 GB 可用空间的位置。完全关闭游戏、L4D2Bridge64、NvRemixBridge；Steam 可保持运行。优先将本包单独解压，不要与上一个测试包混用。
2. 运行 Start-B580-LDB-RTX-Test.cmd。若未找到游戏，输入包含 left4dead2.exe 的目录。脚本下载并核验 LDB v1.3.5、上游 L4D2 RTX v1.2.0-1 和 base mod，临时安装、运行游戏。
3. 启动使用 -gamepadui -dx9、1280x720，菜单可能变化。进入上次已经加载成功的 c1m1_hotel 地图，观察世界画面是否仍为黑色，以及是否继续出现设备丢失或 Lock 错误。出现错误或卡住可关闭游戏。等待命令窗口生成 results/rtx-ldb-b580-*.zip 并恢复原文件，将这一个 ZIP 上传。

脚本不替换你现有的 left4dead2.exe，报告记录它的哈希、版本及大地址空间标志。它会临时备份并恢复游戏目录内的原 Bridge、Mod、配置、相关代理 DLL，以及名称为 L4D2Visual*.dll/asi 的插件文件。若脚本异常中断，先关闭游戏和 Bridge，再运行 Recover-B580-LDB-RTX-Test.cmd。恢复前原文件位于游戏目录 .b580-rtx-test-backup。结果报告中的 visualPluginIsolation.files 为空时，表示脚本没有找到可隔离的插件文件。

结果 ZIP 会包含有效的 dxvk.conf、rtx.conf 和本次会话日志。判定成功至少需要进图后可见世界画面、持续运行且没有 VK_ERROR_DEVICE_LOST。此次降低负载，不用于代表最终画质或帧数。
