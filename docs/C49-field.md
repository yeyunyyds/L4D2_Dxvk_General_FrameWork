# C49 同帧私有读取

基于正式 LDB v2.0.0 和 Remote DXVK 2.6.1。保持 Steam 启动，合并纯 bin 中七个插件及配置文件。C49EarlyGrid 默认关闭，研究包在 C48 模式上开启。不要加载另一套实验 Host 或 Layer。

* 同一 BeforePresent 中，绑定 generation、epoch、serial、UID、Acquire 和生产队列。D3D9 EVENT 为 Pending 或 Complete 时，只允许生产者按序制作额外私有副本，不授予颜色借用。再次核对票据与消费角色，原生 Present 照常继续。最多八笔，间隔至少十六个源序号，只有一笔在途。GPU 读取不消耗克隆的两个二进制信号。
* AfterPresent 记录首次原生结果。只有同一设备、私有颜色复制及 DXVK 归还完成、四图读取围栏完成，才允许复用。克隆占用期间不移交下游。未知完成状态保留隔离，不能据此认定设备销毁安全。比较九处 8×8 BGRA 的逐字节一致性与深度、运动有限值。变化像素不等同于 HUD。
* 源槽满时仅轮询已提交工作。两个来源已完成且原生呈现成功、转换已完成、身份连续、无克隆预约，才允许按已有计数归还。保留最新帧。FLOW 统计压力、成功腾位、丢弃及前一帧状态。SPIKE 记录至少 50 ms 的 Host 区间，按上一帧结束、F7 到达、捕获结束、BeforePresent、AfterPresent、当前结束拆分。无法归属时不分摊。Host 间隔不等同于屏幕显示时间。初次建管线及额外颜色复制可能影响开头样本。
* c49_surface.comp 仅用于离线三角形参考测试，使用已知权重和两帧深度。真实网格、逆绑定、运动覆盖、色调映射与独立 UI 尚未认证。没有启用 Asteria Submit、Arm 或真实 FFX 插帧。

离线读取沿用三份插件日志。支持仅含一份 Host 日志的 ZIP。

```
python scripts/c49_review.py LDGFHost.zip LDGFF7Stage.log LDGF-Studio-Observer.log
```

检查 client_linked 和 exceptions。单份日志中的 exact_queued 只表示私有命令排入队列且票据复核通过。completed_from_pending 还要求同帧原生成功、双重归还与读围栏、全部参考像素一致。后验结果不能用作更早的显示授权。C48 controls 保留原有呈现后读取和低帧统计。
