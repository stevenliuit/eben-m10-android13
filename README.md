# eben-m10-android13 — E人E本 M10（1r1b-m10）Android 13 移植准出包（最终完整版）

E人E本 M10 平板（板型 `1r1b-m10` / 产品 `rk3399_t`，Rockchip RK3399，Android 13，Linux 5.10.157+）的 Android 13 移植准出资料仓库。

本仓库整理并保存：

- 全部内核、U-Boot、设备树、Android 框架/HAL/配置修改（补丁 + 最终完整文件）；
- 内核与 U-Boot 设备树源码、编译 DTB 与反编译 DTS；
- 内核/U-Boot/Android 各项配置、init/rootdir/overlay/modules 配置；
- 新增外部驱动 `rtl8188eu`、`rtl8821cu`、`rtk_btusb` 完整源码；
- 支持网卡清单、当前功能/验收状态、已知限制、构建与刷机指南、测试记录；
- 最终固件的路径、大小、MD5/分区 MD5 与关键模块校验值。

> **2026-12-21 交接提示（先读）**：用户已刷入服务器上的 12-21 09:04 开发整包（MD5 `4b6e33f57a063b92fea26faea1af4a9e`，相对 12-20 发布版仅改 `wifi_hotplug.sh`/`wifi_hotplug.te`，见 `patches/04-post-release-20261221_0904.patch`）并反馈 **UI 卡顿 / App 切换不流畅**。卡顿**尚未修完**：已改 HWC/RGA 3 处源码并编译验证（`patches/03-perf-hwc-rga.patch`），但实测当前“设备合成”比“强制 GPU 合成”更卡（Launcher 滑动 24~30% jank/约 50fps vs 约 1%/60fps），设备合成路径为何更慢尚未定位。**没有包含性能修复的新整包发布**。详细问题、数据、脚本与下一步见 [`docs/11-性能卡顿排查交接.md`](docs/11-性能卡顿排查交接.md) 及 [`docs/HANDOVER-1r1b-m10-Android13.md`](docs/HANDOVER-1r1b-m10-Android13.md) 第 0.6 节。

> **最终完整版固件（2026-12-20 21:28 全量构建，GitHub/资料包最新发布版）**（不放入 Git，体积约 1.7GB）：
> `/home/steven/update_final_1r1b-m10.img`（**注意：服务器该路径现已被 12-21 09:04 开发包覆盖，MD5 已变为 `4b6e33f5...`；12-20 发布版整包文件已被覆盖，资料备份包 `eben-m10-android13_release_20261220_2128.tar.gz` 仅约 10MB 不含 1.7GB 固件；如需 12-20 发布版需按发布文档/源码重打**）
> 大小：`1773003224` 字节；**MD5：`9dba9540174406d94f1f8f9460a5e088`**
> 源文件：`rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261220-212802.img`；构建日志：`build/build_final.log.gz`
> 详见 [`docs/08-版本与固件校验.md`](docs/08-版本与固件校验.md) 与 [`firmware/MD5SUMS.txt`](firmware/MD5SUMS.txt)。

## 1. 目录结构

```text
eben-m10-android13/
├── README.md                         本文件：总览、网卡支持、快速上手
├── CHANGELOG.md                      准出版本变更记录与历史里程碑
├── NOTICE.md                         许可与第三方组件说明
├── docs/
│   ├── 01-硬件与系统规格.md          硬件规格、引脚/总线/驱动对应
│   ├── 02-修改总览.md                按子系统的全部修改与验证状态
│   ├── 03-设备树说明.md              内核 DTS / U-Boot DTS 节点与对齐说明
│   ├── 04-配置说明.md                内核/U-Boot/Android/init/overlay/模块配置
│   ├── 05-USB网卡与蓝牙支持.md       支持网卡、蓝牙、热插拔原理与验证
│   ├── 06-当前功能与已知限制.md      功能验收矩阵、待确认项、限制与注意
│   ├── 07-构建与刷机指南.md          构建、刷机、分区、组合键、验收命令
│   ├── 08-版本与固件校验.md          最终固件/分区/模块校验值与构建日志
│   ├── 09-测试与验证记录.md          实机验证记录与热插拔实测日志
│   ├── 10-硬件配置清单.md            完整硬件规格：CPU/GPU/内存/屏幕/外设接口清单
│   ├── 11-性能卡顿排查交接.md        2026-12-21 UI 卡顿排查进展、A/B 数据、未解根因与下一步
│   └── HANDOVER-1r1b-m10-Android13.md 完整历史交接与排障记录（附录，脱敏版）
├── analysis/
│   └── 2026-12-21-perf/              12-21 性能 A/B 原始 framestats/gfxinfo、脚本、解析器
├── patches/
│   ├── 00-android13.patch            相对基线 SDK 的 Android 部分 tracked 修改（12-20 发布版）
│   ├── 01-kernel-5.10.patch          内核 5.10 tracked 修改（12-20 发布版）
│   ├── 02-uboot.patch                U-Boot tracked 修改（不含二进制 BMP，12-20 发布版）
│   ├── 03-perf-hwc-rga.patch         12-21 HWC/RGA 性能相关源码修改（未入整包）
│   ├── 04-post-release-20261221_0904.patch 12-21 09:04 开发包相对 12-20 发布版的 wifi_hotplug 改动
│   ├── 00-diffstat-all.txt           全部 tracked 文件差异统计（12-20 发布版）
│   └── 00-git-base.txt               基线 commit 信息
├── configs/                          关键配置的完整最终版本（内核/U-Boot/Android/init/props）
├── dts/
│   ├── kernel/                       内核 DTS/DTSI、编译 DTB、反编译 DTS
│   └── uboot/                        U-Boot DTS/DTB
├── source/
│   ├── modified-files/               所有 tracked 修改文件的最终完整副本（按原路径）
│   ├── added-files/                  所有新增源码/配置/固件/电池位图（按原路径）
│   └── external-modules/             三个新增外部模块完整源码（rtl8188eu/rtl8821cu/rtk_btusb）
├── build/
│   ├── build_full_firmware.sh        全量构建脚本
│   └── build_final.log.gz           最终全量构建日志
└── firmware/
    ├── MD5SUMS.txt / SHA256SUMS.txt  固件分区/模块校验值
    ├── firmware-size.txt             最终整包大小
    ├── 8188eu.ko / 8821cu.ko / rtk_btusb.ko  最终编入固件的模块
    └── MiniLoaderAll.bin             下载工具 loader
```

## 2. 支持哪些 USB 网卡

### 2.1 已实机验证支持

| 网卡芯片 | USB VID:PID | 无线能力 | 驱动 / 固件 | 验证 |
|---|---|---|---|---|
| **Realtek RTL8188EU**（`802.11n NIC`） | `0bda:8179`（驱动另登记 `0bda:0179`） | USB 2.0，**2.4GHz 单频 802.11n，纯 WiFi，无蓝牙** | `8188eu.ko`（Realtek v5.7.6.1，固件内嵌）+ `libwifi-hal-rtk.so` | 系统自动加载，`wlan0` 建立，`cmd wifi list-scan-results` 扫到多个 2.4G 热点 |
| **Realtek RTL8821CU**（`802.11ac NIC`，WiFi+BT combo） | `0bda:c820`（另登记 `c821/c82a/c82b/b820/b82b`） | 2.4G + 5G 802.11ac WiFi + **蓝牙 combo** | WiFi：`8821cu.ko`（Realtek v5.12.0.4 + 社区更新）；蓝牙：`rtk_btusb.ko` + `libbt-vendor-realtek.so` + `rtl8821c_fw/config`；主线 `btusb` 通过 `btusb.ignore_realtek=1` 让位 | 用户确认：WiFi 能搜到热点、蓝牙能正常打开并搜到设备；系统 `Wifi is enabled`、蓝牙 state ON |

### 2.2 热插拔 / 换卡（已修复“拔了换另一个不识别”）

**旧版原因**：旧固件开机只按第一张卡加载一个 WiFi 模块（例如只加载 `8188eu.ko`），芯片类型还被 `rk_wifi_ctrl.cpp` 永久缓存，换卡后另一个模块从未加载、识别也仍停留在旧芯片；另外 Android 在网卡拔出时会自动关闭 WiFi，新网卡出现后不会自动重新打开。

**现在方案**：

- `init.insmod.cfg` 开机同时预加载 `8188eu.ko` 与 `8821cu.ko`；两张 Realtek 卡各自 USB ID 不同，内核 USB 核心会按当前插入的卡自动绑定，创建 `wlan0`。
- `wifi_hotplug.sh` 守护服务已迁入 `rk3399_t` 私有目录（`rk3399_t.mk` 拷贝到 `/vendor/bin/`），service 在 `device/rockchip/rk3399/init.rk3399.rc` 并带 `ro.product.device=rk3399_t` guard、`seclabel u:r:wifi_hotplug:s0`（`sepolicy_vendor/wifi_hotplug.te` + `file_contexts`，permissive），不再改动公共 `init.rockchip.rc`/`rootdir.mk`。脚本在 `sys.boot_completed=1` 启动：检测 VID:PID，模块缺失自动 `insmod`；读取 `settings get global wifi_on` 判断用户意图（`0` 表示用户手动关闭，不打扰；网卡拔出导致的框架自动关闭仍保持 `wifi_on=1`），需要时自动 `svc wifi enable` 并每 4 秒持续重试，直到 `Wifi is enabled` 且 `ClientModeManager` 恢复。
- `rk_wifi_ctrl.cpp` 每次重新扫描当前 USB 芯片，不再永久缓存；`ro.product.wifi.default=RTL8821CU` 保证开机无卡时也选择 Realtek HAL。
- 实测：模拟拔出/插回（unbind/bind）自动重新启用 WiFi 并扫描成功；模拟换卡（unload/自动重载 `8821cu.ko`）自动恢复 WiFi 并扫描成功；用户手动关 WiFi 后保持关闭不打扰；实机物理拔插 RTL8821CU ↔ RTL8188EU/U 盘时观察到自动绑定、自动恢复；两模块同时加载无冲突。
- 两张实物网卡交叉换卡复测步骤见 `docs/09-测试与验证记录.md` 5.2 节（最终整包刷入后建议再确认一次）。

### 2.3 仅储备/未逐一验证

- 内核还内置 `rtl8187 / rtl8xxxu / rt2x00 (rt2500usb/rt73usb/rt2800usb) / mt7601u / ath9k_htc / carl9170 / ar5523` 等 USB WiFi 驱动；SDK 预置 `8723cs/8822cs/8822es/8852be/aic8800/rtkm/bcmdhd` 等模块。它们未针对具体硬件逐一实测，不作“已验证支持”承诺。详见 `docs/05-USB网卡与蓝牙支持.md`。

## 3. 当前功能总览

- **显示**：1536×2048 8-lane 双通道 MIPI DSI，左右半屏/触摸方向正确；U-Boot logo、Recovery 无白线；默认亮度 70%、2 分钟息屏、关闭自动亮度。
- **输入**：FocalTech 触摸；Wacom EMR 电磁笔（轮询驱动，含压感）；音量+ 开机 → Loader、音量- 开机 → Recovery；长按电源出关机/重启菜单。
- **音频**：RT5651 外放（LOUT 差分 + MCLK + HAL 修复）；麦克风 routing 已补、采集有数据（实际录音效果待确认）；耳机自动切换未启用。
- **相机**：后摄 IMX258（4096×3072 JPEG）、前摄 GC2375H（1600×1200，正立/亮度正常）、前后摄切换；provider SIGPIPE 修复；相机 App 打开/拍照正常。
- **闪光灯/手电筒**：I2C4 `0x63` LED 驱动 IC + `gpio2_6` 使能脚；下拉快捷手电筒可用，用户确认物理灯亮；相机内闪光拍照待最终肉眼确认。
- **电池/充电/指示灯**：RK818 充电/电量；满电 dsoc=100（不再卡 81%）；USB SDP 850mA；充电 RGB 灯且拔线即灭；手动/自动电池校准逻辑。
- **USB**：micro-USB ADB 息屏不掉线；开机状态下 micro-USB 物理拔插后自动重新枚举并恢复 adb（`&u2phy0_otg { rockchip,dis-u2-susphy; }` 禁止 OTG idle 挂起 PHY；临时 `usb_hotplug` 已删除）；USB-A host0 按原厂 7.1 供电，拔掉 TTL 线后 U 盘/鼠标正常（用户确认）。
- **系统**：默认简体中文 + Asia/Shanghai 时区；长按电源菜单；振动 HAL；CPU/GPU 下限优化（GPU 800MHz / A72 policy4 1008MHz）。**UI 卡顿 / App 切换流畅度问题排查中**：设备合成 vs GPU 合成 A/B 数据与未解根因见 `docs/11-性能卡顿排查交接.md`。
- **无线**：RTL8188EU 2.4G WiFi、RTL8821CU WiFi+蓝牙、USB 网卡热插拔/换卡自动恢复。

### 已知限制/使用注意（摘要）

- **不要同时连接 TTL 串口线和 micro-USB 到同一台电脑**（地环路会导致闪屏、USB-A 外设异常）；功能验收时拔掉 TTL 线并使用质量良好的 micro-USB 线。
- **不要在 micro-USB 插着电脑时手动打开 `otg_switch`**（本机升压会与 PC VBUS 顶电）。
- GPS 未室外实测；耳机自动切换未启用；实际录音效果、震动震感、关机充电动画/1% 图标、相机内闪光、断电池重接校准、清数据首启中文/时区建议用户最终确认。
- 完整列表见 `docs/06-当前功能与已知限制.md`。

## 4. 构建与刷机快速入口

- 完整构建：`bash /home/steven/build_full_firmware.sh`（源码见 `build/build_full_firmware.sh`，说明见 `docs/07-构建与刷机指南.md`）。
- 刷机：RKDevTool 选择整包（12-20 发布版校验 MD5 `9dba9540174406d94f1f8f9460a5e088`；服务器 `/home/steven/update_final_1r1b-m10.img` 现为 12-21 09:04 开发包，校验 MD5 `4b6e33f57a063b92fea26faea1af4a9e`）；或按分区刷 `uboot/trust/boot/recovery/resource/super`。
- 性能/卡顿交接：`docs/11-性能卡顿排查交接.md`、`patches/03-perf-hwc-rga.patch`、`analysis/2026-12-21-perf/`。
- 进入模式：关机后音量+ + USB → Loader；音量- + 开机 → Recovery；音量+ + 电源（Maskrom）救砖。
- 分区 MD5、模块 MD5 与构建日志见 `docs/08-版本与固件校验.md`；模块校验文件 `firmware/MD5SUMS.txt`。

## 5. 基线/范围

- 源码基线：`/home/steven/rk-board-dev/android13/rk-android13`，commit `b8d42fdab70644c629f2b4710d3cb27f49cf3d98`（master）。当前工作区另有未入发布版的 HWC/RGA 性能改动（`patches/03-perf-hwc-rga.patch`）与 12-21 09:04 的 `wifi_hotplug` 改动（`patches/04-post-release-20261221_0904.patch`）。
- 产品范围：`rk3399_t`（`1r1b-m10`）；共享路径改动通过产品开关/属性/默认关闭参数隔离，未启用 `cm01-rk3399` 的新增功能（`BOARD_RTK_BTUSB`、`btusb.ignore_realtek=1`、`BOARD_PWM_BL_QUIESCENT`、`ro.product.wifi.default` 等）。详细信息见 `docs/02-修改总览.md` 第 7 节。
- 原厂 Android 7.1.2 参考机仅用于只读对照，未修改/未推送任何内容。
