# 变更记录（Changelog）

## 准出版本：2026-12-20（2026年 12月 20日 星期日 19:30:37 CST 全量构建）

### 新增/修复

- **USB 网卡 RTL8188EU（0bda:8179，2.4G 单频纯 WiFi）支持**：新增 `external/wifi_driver/rtl8188eu/` 并完成 Linux 5.10/Clang 适配，`8188eu.ko` 打包进 vendor_dlkm；系统自动加载，`wlan0` 建立，扫描 2.4G 热点成功。
- **USB 无线网卡热插拔 / 换卡支持**：
  - `init.insmod.cfg` 预加载 `8188eu.ko` 与 `8821cu.ko`；
  - 新增 `wifi_hotplug.sh` 守护服务（`init.rockchip.rc`），检测 Realtek USB 网卡、自动加载缺失模块；依据 `settings get global wifi_on` 判断用户意图，自动重新开启 WiFi 并持续重试直到客户端模式恢复（用户手动关闭 WiFi 时不打扰）；
  - `rk_wifi_ctrl.cpp` 去掉芯片类型永久缓存，改为每次重新扫描；`rk3399_t.mk` 增加 `ro.product.wifi.default=RTL8821CU` 作为无卡开机时的 Realtek HAL fallback；
  - 实机模拟 unbind/bind、rmmod/自动重载、用户关闭 WiFi 边界均验证；实机物理换卡过程观察到 RTL8821CU/RTL8188EU 自动绑定与守护脚本自动恢复，最终包刷入后建议按 docs/09 再走一遍交叉插拔。
- **最终整包**：`/home/steven/update_final_1r1b-m10.img`
  - 大小：`1773003224` 字节
  - MD5：`d67f5c8e6872e0ade1a6f60570c35800`
  - 源文件：`rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261220-193028.img`
  - 分区 MD5：boot `ceb2ee1863e8c3bacad1ab10046aaeec`、recovery `00761504736dcd28877ecb4812a326ec`、resource `b96ca7e62853a83c88bd368198eaf6fa`、uboot `0f4a7d9560a390c4ccbffc678b50ebbe`、super `860aa48e0e0782db07a2a1841bc67805`
  - 构建日志：`build/build_dec20o.log.gz`

### 此前（2026-12-20 18:28）已完成并包含

- RTL8821CU（0bda:c820）WiFi 驱动 `8821cu.ko` + HAL 识别；RTL8821C 蓝牙 `rtk_btusb.ko` + `libbt-vendor-realtek` + `btusb.ignore_realtek=1`，用户确认 WiFi/蓝牙可用。
- Recovery 白线修复（`pwm_bl.quiescent=1` + `recovery_backlight.sh`），用户确认。
- 相机 provider SIGPIPE 修复 + 闪光灯时间戳 compat ioctl；相机打开/拍照正常。
- 手电筒/闪光灯 I2C 驱动（0x63）+ 使能脚 + 灯光 HAL 修复；充电指示灯拔线即灭。
- 按原厂 Android 7.1 fdt 对齐内核/U-Boot DTS（SD/TC-PHY/板载 WiFi/PMIC LDO/耳机/USB 大口供电）；确认 TTL 串口地环路是闪屏/USB 异常主因。
- 相机前后摄、电池 dsoc 100、USB SDP 850mA、默认中文/上海时区、长按电源菜单、组合键 Loader/Recovery、震动 HAL、性能下限等修复。

## 历史里程碑摘要（2026-12-13 ~ 2026-12-20）

| 日期 | 里程碑 |
|---|---|
| 12-13 | 初始 Android 13 移植：显示/触摸/按键/存储/音频/传感器；`1r1b-m10` DTS/defconfig 建立 |
| 12-14 ~ 12-16 | 电磁笔轮询修复、RT5651 MCLK/通路/外放、长按电源菜单、震动马达、U-Boot logo/充电动画移植、显示时钟链与 `dual-channel-swap` |
| 12-17 | 后摄 IMX258 与 MIPI RX 链路修复，前摄 GC2375H 接入；USB dwc3 自动休眠修复；关机充电 1% 档电池图 |
| 12-18 | 后摄/前摄拍照与切换、前摄 RAW/270°/tuning、闪光灯权限、中文/中国时区、充电 RGB LED 节点与 HAL id 修复、时区框架兜底、U-Boot 音量键 Loader/Recovery、电池校准/SDP 850mA |
| 12-19 | 电池卡 81% 修复（rsoc≥100 直接 dsoc=100）；充电灯拔线即灭；手电筒/闪光灯 I2C 0x63 驱动；最终全量脚本建立 |
| 12-20 | 相机 provider SIGPIPE/闪光灯 compat ioctl；原厂 7.1 fdt 对齐 DTS；Recovery 白线修复；RTL8821CU WiFi+蓝牙；RTL8188EU WiFi；USB 网卡热插拔/换卡支持（本版） |

完整逐项记录、排障过程和验证日志见 `docs/HANDOVER-1r1b-m10-Android13.md`。
