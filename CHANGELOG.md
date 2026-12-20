# 变更记录（Changelog）

## 最终完整版：2026-12-20（2026年 12月 20日 星期日 21:28:02 CST 全量构建）

### 本版新增/修复

- **开机状态下 micro-USB 拔插后电脑不再识别：根因修复**：
  - 根因：OTG idle 时 `rockchip_usb2phy_power_off()` 挂起 PHY，UTMI `bvalid` 状态不再更新，插回时检测不到 VBUS，DWC3 不重新枚举；
  - 修复：`1r1b-m10.dts` 的 `&u2phy0_otg` 增加 `rockchip,dis-u2-susphy;`，禁止 OTG 路径自动挂起 PHY；
  - 临时 `usb_hotplug` 脚本、init service 与拷贝规则全部删除，不再依赖 `sys.usb.config none → adb` 重建 gadget；
  - 实机验证：首次 + 连续 2 次物理拔插均自动重新枚举并恢复 adb（`extcon USB 1→0` / `udc=not attached` → `dwc3 device reset` / `USB_STATE=CONNECTED/CONFIGURED`），无重启。
- **`wifi_hotplug` 迁移到 `rk3399_t` 私有目录 + 专用 SELinux 域**：
  - `wifi_hotplug.sh` 移到 `device/rockchip/rk3399/rk3399_t/`，`rk3399_t.mk` 负责拷贝到 `/vendor/bin/`；
  - service 移入 `device/rockchip/rk3399/init.rk3399.rc`，`seclabel u:r:wifi_hotplug:s0`，仅 `ro.product.device=rk3399_t` 启动；
  - 新增 `sepolicy_vendor/wifi_hotplug.te`（permissive）与 `file_contexts` 中 `/vendor/bin/wifi_hotplug\.sh → wifi_hotplug_exec`；
  - 撤销 `device/rockchip/common/rootdir/init.rockchip.rc`、`rootdir.mk` 中公共路径改动（`rootdir.mk` 仅保留 `recovery_backlight.sh` 拷贝），不影响 `cm01-rk3399`；
  - overlay 环境验证服务启动机制（临时 `autosync` 标签）；最终 vendor CIL 已静态确认；整包刷入后复核最终 `u:r:wifi_hotplug:s0` 标签。
- **保留此前全部修复**：相机 provider SIGPIPE + 闪光灯 compat ioctl、Recovery 无白线、RTL8821CU WiFi+蓝牙、RTL8188EU 2.4G WiFi、USB 网卡热插拔/换卡自动恢复、充电灯/手电筒/闪光灯、USB 大口（TTL 地环路说明）、默认中文/上海时区、电池 dsoc 100 等。
- **最终整包**：`/home/steven/update_final_1r1b-m10.img`
  - 大小：`1773003224` 字节
  - MD5：`9dba9540174406d94f1f8f9460a5e088`
  - 源文件：`rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261220-212802.img`
  - 分区 MD5：boot `0bcb50bf106b9c19d49fdfd11683eeb9`、recovery `26b0611ad3b0293ea5739ec23c610d2d`、resource `cc0737cbbe4760a7a8a01ce36d191bec`、uboot `0f4a7d9560a390c4ccbffc678b50ebbe`、super `6fc8265c5ea14107df62d4a2e0179cdd`
  - 关键模块：`8188eu.ko` MD5 `984b357fb01f90dccbf8839e2960ff08`、`8821cu.ko` `1db61c2fbfdd7284b0f198643174b765`、`rtk_btusb.ko` `49830cd288fd0c9f9dfa78d491a14ae0`、`wifi_hotplug.sh` `6ec8053e94afb0d43ff47143b9b520da`
  - 构建日志：`build/build_final.log.gz`（服务器 `/home/steven/build_final4.log`）

### 此前（2026-12-20 19:48）已完成并包含

- **USB 网卡热插拔/换卡支持**：`init.insmod.cfg` 预加载 `8188eu.ko` 与 `8821cu.ko`；`wifi_hotplug.sh` 守护服务检测 Realtek USB 网卡、自动加载缺失模块，依据 `settings get global wifi_on` 判断用户意图并持续重试恢复 WiFi；`rk_wifi_ctrl.cpp` 每次重新扫描芯片不再缓存；`ro.product.wifi.default=RTL8821CU` 作为无卡开机 fallback；实机模拟 unbind/bind、rmmod/自动重载、用户关闭 WiFi 边界及物理交叉插拔验证。
- **USB WiFi RTL8188EU（0bda:8179，2.4G 单频）**：新增 `external/wifi_driver/rtl8188eu/` 并适配 Linux 5.10/Clang，`8188eu.ko` 打包进 vendor_dlkm，扫描 2.4G 热点成功。
- **USB WiFi RTL8821CU（0bda:c820）+ 蓝牙**：`8821cu.ko` + `rtk_btusb.ko` + Realtek HAL，`btusb.ignore_realtek=1`；用户确认 WiFi/蓝牙可用。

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
| 12-20 | 相机 provider SIGPIPE/闪光灯 compat ioctl；原厂 7.1 fdt 对齐 DTS；Recovery 白线修复；RTL8821CU WiFi+蓝牙；RTL8188EU WiFi；USB 网卡热插拔/换卡；**USB 拔插 PHY 根治（`dis-u2-susphy`）+ 删除 `usb_hotplug` + `wifi_hotplug` 迁入 `rk3399_t`/专用 SELinux 域（最终版）** |

完整逐项记录、排障过程和验证日志见 `docs/HANDOVER-1r1b-m10-Android13.md`。
