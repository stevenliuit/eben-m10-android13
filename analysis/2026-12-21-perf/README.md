# 2026-12-21 UI 卡顿 / 性能排查原始数据

本目录是 2026-12-21 在设备 `2f57e3e5f9d2e06`（已刷 12-21 09:04 开发包，临时 bind-mount `hwc_new4.so` + 修复后 `librga.so`）上的测试脚本与原始输出。完整分析、结论和下一步见 [`docs/11-性能卡顿排查交接.md`](../../docs/11-性能卡顿排查交接.md)。

## 文件说明

- `bench_ab_final.sh`：Launcher 滑动 A/B（`vendor.hwc.compose_policy=6` 设备合成 vs `0` 强制 GPU 合成，交替 3 轮）——**主结果**。
- `bench_ab_long.sh`：更早的 1800ms 长滑 A/B。
- `capture_framestats_device_comp.sh` / `capture_framestats_client_comp.sh`：单次 2×1200ms 手势抓取 `dumpsys gfxinfo framestats` 与汇总。
- `framestats_device_comp_p6.txt` / `gfxinfo_device_comp_p6.txt`：设备合成（policy=6）原始数据。
- `framestats_client_comp_p0.txt` / `gfxinfo_client_comp_p0.txt`：GPU 合成（policy=0）原始数据。
- `analyze_fs.py`：解析 framestats，输出阶段耗时（`python analyze_fs.py <file>`）。
- `diag_reasons_now.sh`：检查 HWC 回退原因（`go to GPU GLES`）与层表/合成标志。
- `probe_rot0.sh`：临时切 `user_rotation=0` 检查层 Transform / 合成，测试完恢复 `1`。
- `test_rot_hwc.sh`：bind-mount `hwc_new4.so`、重启 composer、检查 `isSupportRkRga`/层表/回退原因（含 `screencap`）。

## bench_ab_final.sh 原始输出（2026-12-21）

```text
A1 pol=6 comp=[ usesDeviceComposition=true usesClientComposition=false ] Total frames rendered: 297|Janky frames: 90 (30.30%)|50th percentile: 42ms|90th percentile: 65ms|50th gpu percentile: 14ms|Number Slow UI thread: 56|Number Slow issue draw commands: 88|
B1 pol=0 comp=[ usesDeviceComposition=false usesClientComposition=true ] Total frames rendered: 385|Janky frames: 4 (1.04%)|50th percentile: 21ms|90th percentile: 23ms|50th gpu percentile: 6ms|Number Slow UI thread: 0|Number Slow issue draw commands: 4|
A2 pol=6 comp=[ usesDeviceComposition=true usesClientComposition=false ] Total frames rendered: 312|Janky frames: 76 (24.36%)|50th percentile: 40ms|90th percentile: 57ms|50th gpu percentile: 13ms|Number Slow UI thread: 60|Number Slow issue draw commands: 76|
B2 pol=0 comp=[ usesDeviceComposition=false usesClientComposition=true ] Total frames rendered: 387|Janky frames: 4 (1.03%)|50th percentile: 21ms|90th percentile: 23ms|50th gpu percentile: 6ms|Number Slow UI thread: 0|Number Slow issue draw commands: 4|
A3 pol=6 comp=[ usesDeviceComposition=true usesClientComposition=false ] Total frames rendered: 309|Janky frames: 82 (26.54%)|50th percentile: 38ms|90th percentile: 61ms|50th gpu percentile: 13ms|Number Slow UI thread: 50|Number Slow issue draw commands: 82|
B3 pol=0 comp=[ usesDeviceComposition=false usesClientComposition=true ] Total frames rendered: 390|Janky frames: 4 (1.03%)|50th percentile: 21ms|90th percentile: 24ms|50th gpu percentile: 6ms|Number Slow UI thread: 0|Number Slow issue draw commands: 4|
```

## 关键结论

- 设备合成（policy=6）明显慢于强制 GPU 合成（policy=0）：Launcher Janky 24~30% / 约 50fps vs 约 1% / 约 60fps。
- framestats：`DequeueBufferDuration` 14.10ms vs 9.45ms、`IntendedVsync→FrameCompleted` 55.26ms vs 39.77ms、`Vsync→HandleInputStart` 10.77ms vs 5.98ms；App UI 工作仅约 1~2ms。
- `FrameCompleted`/`GpuCompleted` 来自 `ASurfaceControlStats` acquire 时间（SurfaceFlinger 锁存/消费），说明瓶颈在设备合成模式下 SF/HWC 消费/回收应用 buffer 的链路，而不是 App CPU/GPU 绘制或降频。
- 根因尚未定位；重点怀疑 `drmdisplaycompositor.cpp` 队列深度 1、`CommitFrame` 逐层 `sync_wait(acquire_fence)`、release fence 时序、HWC2On1/`hwc_prepare` 开销、VOP 多平面，详见交接文档第 5 节。
