LDB 1.3.5 + L4D2 RTX Remix / Arc B580 进图停滞诊断

目标：确定上次卡在进图页面时，游戏是否执行到 Host_NewGame，以及游戏与 Host 卡在哪个线程。保留上次的 PS 3.0、Custom/Importance Sampled 和 L4D2Visual 临时隔离设置，直接请求启动 c1m1_hotel。若 180 秒后仍没有 Host_NewGame，脚本自动保存游戏和 Host 的小型线程转储。FG 不参与实验。

1. 将本 ZIP 解压到至少有 5 GB 可用空间的位置。完全关闭游戏、L4D2Bridge64、NvRemixBridge；Steam 可保持运行。优先将本包单独解压，不要与上一个测试包混用。
2. 运行 Start-B580-LDB-RTX-Test.cmd。若未找到游戏，输入包含 left4dead2.exe 的目录。脚本下载并核验 LDB v1.3.5、上游 L4D2 RTX v1.2.0-1 和 base mod，临时安装、运行游戏。
3. 启动使用 -gamepadui -dx9，并自动执行 +map c1m1_hotel；无需再从菜单选地图。若 180 秒后仍未开始新游戏，命令窗口会自动保存线程诊断，此时可关闭卡住的游戏。若正常进图，观察世界是否可见以及是否发生 GPU 丢失，再关闭游戏。等待脚本生成 results/rtx-ldb-b580-*.zip 并恢复原文件，上传这一个 ZIP。

脚本不替换你现有的 left4dead2.exe，报告记录它的哈希、版本及大地址空间标志。它会临时备份并恢复游戏目录内的原 Bridge、Mod、配置、相关代理 DLL，以及名称为 L4D2Visual*.dll/asi 的插件文件。若脚本异常中断，先关闭游戏和 Bridge，再运行 Recover-B580-LDB-RTX-Test.cmd。恢复前原文件位于游戏目录 .b580-rtx-test-backup。结果报告中的 visualPluginIsolation.files 为空时，表示脚本没有找到可隔离的插件文件。

结果 ZIP 包含阶段时间线、有效配置及本次会话日志。卡住时还包含游戏与 Host 的小型线程转储（.dmp）；转储可能含进程内存片段，请在上传前按需检查。若单份转储超过 128 MB，脚本不会将其加入 ZIP，并在报告中记录大小。判定成功至少需要进图后可见世界画面、持续运行且没有 VK_ERROR_DEVICE_LOST。
