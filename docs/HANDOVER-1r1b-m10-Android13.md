> 说明：本文为完整开发/排障交接记录（附录）。发布到 GitHub 的版本已对构建服务器地址/口令/hostkey 脱敏；最新准出信息以 `README.md` 与 `docs/01~11` 为准。

# E人E本 M10 (1r1b-m10) Android 13 / RK3399 5.10 移植交接文档

> 给接手修复的 AI / 工程师。内容包含：环境与构建方法、已修复项（怎么改的）、
> 排查过程与结论、**尚未修复的问题 + 排查思路和经验**、参考材料。
>
> **最新状态（2026-12-21 13:40，优先读 0.6 节与 `docs/11-性能卡顿排查交接.md`）**：
> 用户已刷入 **2026-12-21 09:04 开发整包**（服务器 `/home/steven/update_final_1r1b-m10.img` 现已是这一版，MD5 `4b6e33f57a063b92fea26faea1af4a9e`，1,773,003,224 字节；相对 12-20 21:28 仅 `wifi_hotplug.sh`/`wifi_hotplug.te` 小改，见 `patches/04-post-release-20261221_0904.patch`）并反馈 **UI 卡顿 / App 切换不流畅**。
> **UI 卡顿尚未修完，尚无包含性能修复的新整包**：HWC/RGA 源码已改 3 处并编译（`patches/03-perf-hwc-rga.patch`；`librga.so` MD5 `46b6e7879a0d3432374ee7eac1a5b917` 196,744 字节、`hwcomposer.rk30board.so` MD5 `d68423b62ad3704474fc1b60bed194dd` 537,808 字节，仅做过临时 bind-mount 验证）；**实测设备合成（`vendor.hwc.compose_policy=6`）Launcher 滑动 24.4%~30.3% jank / 约 50fps，反而比强制 GPU 合成（`policy=0`，约 1.0% jank / 约 60fps）更卡**，设备合成路径为何更慢尚未定位——这是下一个 AI 的首要任务（详见 0.6 节与 `docs/11-性能卡顿排查交接.md`）。
> 注意：**12-20 21:28 发布版整包已被 12-21 09:04 覆盖**，`/home/steven/eben-m10-android13_release_20261220_2128.tar.gz` 只是资料包（约 10MB，不含 1.7GB 固件）；如需回退/对照 12-20 发布版需按 12-20 发布文档与源码重打。以下 12-20 21:28 状态为 GitHub/资料包最新发布版的验收记录。
>
> **发布状态（2026-12-20 21:28，权威总览见下方「0. 交付状态总览」，接手先读第 0 节）**：
> 最新完整固件 **`/home/steven/update_final_1r1b-m10.img`**
> （MD5 `9dba9540174406d94f1f8f9460a5e088`，1,773,003,224 字节；
> 源 `rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261220-212802.img`）。
> 本轮（12-20 晚）最终修复：
> - **开机状态下 micro-USB 拔插后电脑不再识别已根治**：`&u2phy0_otg` 增加 `rockchip,dis-u2-susphy;` 禁止 OTG idle 挂起 PHY；实测物理拔插首次 + 连续 2 次复测均自动重新枚举并恢复 adb；临时 `usb_hotplug` 脚本/服务/拷贝规则已彻底删除（8.39）；
> - **`wifi_hotplug` 迁移到 `rk3399_t` 私有目录并新增 SELinux 专用域 `wifi_hotplug`**：service 移入 `device/rockchip/rk3399/init.rk3399.rc` 并带 `ro.product.device=rk3399_t` guard，`seclabel u:r:wifi_hotplug:s0`（permissive）；`init.rockchip.rc`/`rootdir.mk` 中公共路径改动已撤销（8.40）；
> - 此前 12-20 已解决并实机确认：相机 App 打开不再崩溃（provider `SIGPIPE` + 闪光灯时间戳 compat ioctl，8.24）；USB 大口（host0）连电脑充电时可正常识别 U 盘/鼠标（TTL 串口地环路确认，拔掉 TTL 线 + 良好 micro-USB 线，8.29）；屏幕闪烁真因为 TTL 串口线与 micro-USB 同接电脑地环路（8.29）；Recovery 切换白线修复（`pwm_bl.quiescent=1` + `recovery_backlight.sh`，8.31）；USB 无线网卡 RTL8821CU WiFi+蓝牙（8.32/8.33）与 RTL8188EU 2.4G WiFi（8.35）；USB 网卡热插拔/换卡自动恢复（8.37）。
> 此前已修复并验证：默认中文+中国时区、充电指示灯（拔线即灭）、手电筒/闪光灯（I2C 驱动+使能脚）、灯光 HAL、U-Boot 音量键、电池 dsoc。

---

## 0. 交付状态总览（2026-12-20 21:28 发布基线；2026-12-21 最新进展见 0.6；接手 AI 先读这一节）

> 0.1–0.5 是 **2026-12-20 21:28 发布版**（GitHub/资料包最新发布版）的状态汇总；**2026-12-21 用户已刷入 09:04 开发包，性能修复与 UI 卡顿排查的最新状态见 0.6，优先阅读 0.6 与 `docs/11-性能卡顿排查交接.md`。**
> 第 3–7 节是历史修复记录，其中部分“未修/未验证”的描述已被第 8 节或本节更新（旧标题处已加注说明）。

### 0.1 最新交付固件（服务器）
- 路径：`/home/steven/update_final_1r1b-m10.img`
- 大小：`1,773,003,224` 字节；**MD5 `9dba9540174406d94f1f8f9460a5e088`**
- 源文件：`rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261220-212802.img`（构建完成 2026年 12月 20日 星期日 21:28:02 CST，打包完成 21:28:11 CST）
- 分区校验：
  - `boot.img` MD5 `0bcb50bf106b9c19d49fdfd11683eeb9`（内核 5.10.157+；含全部内核改动 + `btusb.ignore_realtek=1` cmdline；DTB 含 `&u2phy0_otg { rockchip,dis-u2-susphy; }`）
  - `recovery.img` MD5 `26b0611ad3b0293ea5739ec23c610d2d`（保留 `pwm_bl.quiescent=1` + `recovery_backlight` 服务）
  - `resource.img` MD5 `cc0737cbbe4760a7a8a01ce36d191bec`
  - `uboot.img` MD5 `0f4a7d9560a390c4ccbffc678b50ebbe`（U-Boot DTS 对齐原厂）
  - `super.img` MD5 `6fc8265c5ea14107df62d4a2e0179cdd`（含 `8188eu.ko`、`8821cu.ko`、`rtk_btusb.ko`、新 `librkwifi-ctrl.so`、`wifi_hotplug.sh`、`init.insmod.cfg`、ueventd 规则；`wifi_hotplug` 服务在 `init.rk3399.rc` + 专用 SELinux 域；无 `usb_hotplug`）
- 关键模块：`8188eu.ko` 3,013,144 字节 MD5 `984b357fb01f90dccbf8839e2960ff08`；`8821cu.ko` 3,892,224 字节 MD5 `1db61c2fbfdd7284b0f198643174b765`；`rtk_btusb.ko` 108,656 字节 MD5 `49830cd288fd0c9f9dfa78d491a14ae0`；`wifi_hotplug.sh` 3,207 字节 MD5 `6ec8053e94afb0d43ff47143b9b520da`。详见 `docs/08-版本与固件校验.md`、`firmware/MD5SUMS.txt`。
- 本次为 USB 物理拔插 PHY 根治 + `wifi_hotplug` 迁移/SELinux 的最终全量构建（日志服务器 `/home/steven/build_final4.log`，资料包内 `build/build_final.log.gz`）；此前 19:48 版 MD5 为 `4cd2dfae739c64d161d9761fb35ecdd3`。
- 全量构建脚本：`/home/steven/build_full_firmware.sh`（已含 `rtl8821cu`、`rtl8188eu`、`rtk_btusb` 模块构建步骤）。
- 产品范围：改动仅针对 `rk3399_t`（`1r1b-m10`）；共享文件改动均通过产品开关/属性/默认关闭参数隔离，`cm01-rk3399` 不启用 `BOARD_RTK_BTUSB`/`btusb.ignore_realtek=1`/`BOARD_PWM_BL_QUIESCENT`/`ro.product.wifi.default` 等；`wifi_hotplug` 脚本与服务已迁入 `rk3399_t` 专属路径/guard，新增 SELinux 类型仅针对该脚本文件。

> **注意（2026-12-21）**：服务器 `/home/steven/update_final_1r1b-m10.img` 已被 12-21 09:04 开发包覆盖（MD5 `4b6e33f57a063b92fea26faea1af4a9e`），不再对应本节 12-20 发布版校验值；GitHub/资料包 `firmware/` 与 `source/` 仍对应 12-20 21:28 发布版。12-21 进展与最新产物见 0.6。

### 0.2 设备当前状态（2026-12-20 21:28 后实测）
- adb serial：`2f57e3e5f9d2e06`（每次操作前先 `adb devices` 确认；重启后需 `adb root`）。
- **当前是 overlay 测试环境，尚未刷入 21:28 最终整包**：`/system`、`/vendor`、`/product`、`/system_ext`、`/vendor_dlkm`、`/odm` 等由 `/mnt/scratch/overlay/*/upper` overlay 挂载（测试时用于注入 `wifi_hotplug.sh`、`init.rk3399.rc` 等）；reboot 即恢复原分区内容，最终状态需以整包刷入后为准。
- 内核/DTB：`uname -a` 为 `5.10.157+ #143 SMP PREEMPT Sun Dec 20 17:39:10 CST 2026`（本次只改 DTB，`Image` 未变）；已刷入含 PHY 修复的 `boot.img`，live DTB `/proc/device-tree/syscon@ff770000/usb2-phy@e450/otg-port/rockchip,dis-u2-susphy` 存在。
- **USB 物理拔插实测**：首次实测 + 连续 2 次复测（`/data/local/tmp/usb_replug.log`）均 `extcon USB 1→0` → `dwc3 device disconnect` / `udc=not attached`，插回后 `dwc3 device reset` → `USB_STATE=CONNECTED/CONFIGURED`，adb 自动恢复；无重启、无 `usb_hotplug` 服务。
- **`wifi_hotplug` 当前运行态**：overlay 中 init service 临时改为 `seclabel u:r:autosync:s0`（用于确认启动机制），`init.svc.wifi_hotplug=running`，进程 PID 约 1265；源码/最终整包中为 `seclabel u:r:wifi_hotplug:s0`。当前设备加载的 `/sys/fs/selinux/policy` 是 overlay 挂载前加载的旧策略，不含 `wifi_hotplug` 类型，因此最终 SELinux 标签需刷入 21:28 整包（清掉 scratch/overlay）后验证；最终 vendor CIL 已静态确认含 `(type wifi_hotplug)`、`(typepermissive wifi_hotplug)`、`(typetransition init_33_0 wifi_hotplug_exec process wifi_hotplug)`。
- 当前/此前已测功能：RTL8821CU WiFi+蓝牙、RTL8188EU 2.4G WiFi、网卡热插拔/换卡（8.32~8.37）；相机 App/拍照、手电筒/闪光灯、充电灯、Recovery 无白线、USB 大口拔掉 TTL 后正常（8.24/8.29/8.31）；电池满电 `capacity=100/Full`。

> **状态更新（2026-12-21）**：用户随后已刷入 12-21 09:04 整包（清除了 overlay；`mSafeMode=false`，无测试 overlay，`/vendor` 内 HWC/librga/wifi_hotplug 校验与 09:04 包一致）；设备当前还临时 bind-mount 了新的 librga/HWC 用于性能验证（重启即清除）。最新设备状态与 UI 卡顿排查见 0.6。

### 0.3 已修复且已验证（可视为完成）

| 分类 | 项目 | 修复要点 / 位置 | 验证 |
|---|---|---|---|
| 显示 | 左右两半互换 | `1r1b-m10-board.dtsi` `&vopb { rockchip,dual-channel-swap; }`（3.1） | 显示正常 |
| 输入 | 触摸位置/旋转错 | `rk3399_t.mk` `ro.surface_flinger.primary_display_orientation=ORIENTATION_0`（3.2） | 触摸位置正确 |
| 输入 | 电磁笔无响应 | `wacom_i2c.c` 改轮询 + `INPUT_PROP_DIRECT`（3.8） | 用户确认笔迹正常且不再闪屏 |
| 音频 | 外放无声 | rt5651 MCLK + HAL 跳过无 HDMI 声卡分支 + LOUT DIFF 通路（3.9） | 用户确认外放有声 |
| 电源 | 长按电源无菜单 | overlay `config_longPressOnPowerBehavior=1`（3.10） | 用户确认出现关机/重启菜单 |
| USB | adb 息屏掉线 | `dwc3/core.c` autosuspend delay `100 → -1`（3.14） | `autosuspend_delay_ms=-1`，adb 稳定 |
| 相机 | 后摄预览/拍照卡住 | `camera_engine_rkisp` 忽略 AE precapture + `ControlUnit` 接 Flash 子设备（8.1） | 实拍 4096x3072 JPEG 成功（8.11） |
| 相机 | 前摄隐藏/过暗/旋转 90° | profile `FRONT`、gc2375h 改 `SENSOR_TYPE_RAW`、orientation `270`、tuning `1600x1200`（8.2/8.8） | 实拍 1600x1200 正立、亮度正常（8.11） |
| 相机 | 下拉快捷无手电筒开关 | 增加 `android.hardware.camera.flash-autofocus.xml` 权限（8.9） | QS tile 出现且可开关，torch 日志/GPIO 跟随（物理灯见 0.5） |
| 电池 | 断电池/电量异常校准 | `rk818_battery.c` OCV 无效/偏差时改用实测电压 + 手动 `echo o` 校准（8.4） | 手动校准 `10→38` 实测；自动兜底见 0.4 |
| 电池 | USB 睡眠不充电 | `rk818_charger.c` USB SDP 限流 `450→850mA`（8.5） | 充电电流转正；PC 500mA 口仍慢，建议 5V/2A 墙充 |
| 音频 | 插 USB 开机通知无声 | `audio_hw.c` 防御性修复并编入（8.6） | 用户在 d670 版反馈开机通知声音正常（8.8） |
| 系统 | 默认简体中文 + 中国时区 | `rk3399_t.mk` `PRODUCT_LOCALES := zh_CN en_US` + locale/timezone overrides；`SystemServer.java` 无效时读 `ro.product.default_timezone`；该属性=Asia/Shanghai（8.12/8.15/8.16） | 设备当前四项属性均为中文/上海、`date` 为 CST；清数据首启建议复测（0.4） |
| 引导 | 音量+开机→Loader；音量-开机→Recovery | `u-boot/arch/arm/mach-rockchip/boot_rkimg.c` `setup_download_mode()` 读 SARADC ch1 原始值：`<=31` 音量+→download，`<700` 音量-→recovery-key（8.17/8.18） | 用户确认组合键生效；不按键正常开机 |
| 电池 | 卡 81% | `rk818_battery.c` `rk818_bat_finish_algorithm()` 中 `rsoc>=100` 直接 `dsoc=100` 并打印 `battery full: dsoc forced to 100`（8.18） | 实机 `capacity=100/Full`，dmesg 命中，内核 #135 |
| 灯光 | 充电/通知指示灯软件链路 | `1r1b-m10-board.dtsi` 新增 `gpio-leds`（led_r/g/b=GPIO2_A2/A3/A4）；`Lights.cpp` `light.id = static_cast<int>(type)`（8.13/8.14） | `led` sysfs 存在，`dumpsys lights` 有 `Light id=3`，满电 `led_g=255`/充电 `led_r=led_g=255`（**物理灯见 0.4**） |
| 灯光 | 充电指示灯拔线后常亮 | `rk818_battery.c` 的 `POWER_SUPPLY_PROP_STATUS` 只在充电器在线且满电时上报 `FULL`，离线报 `DISCHARGING`；`rk818_charger.c` 插拔后立即 `power_supply_changed()`（8.20） | 采样日志 + 用户肉眼确认：拔线 1 秒内 `status=Discharging`、`led_g=0`、灯灭；插回恢复 `Charging`、绿灯亮 |
| 灯光 | 手电筒/闪光灯物理 LED 不亮 | 根因：闪光灯 IC（i2c4@0x63）被 `gpio2_6`（VCMGpioPwdn）关断；`rk_gpio_flash.c` 改为 I2C 控制（0x80 off / 0x8b torch / 0x8f flash）+ `flash-power-gpios` 上电；DT 相应修改（8.21） | 用户确认：V4L2 子设备 torch 模式亮；系统快捷设置"手电筒"亮 |
| 引导 | Recovery 切换白线/闪横线 | `make_boot.mk` 恢复 recovery cmdline 的 `pwm_bl.quiescent=1`；新增 `recovery_backlight.sh` + recovery init 服务在 UI 就绪后开背光（8.31） | 用户确认：白线没了、菜单正常显示 |
| 无线 | USB WiFi RTL8821CU（0bda:c820） | 新增 `external/wifi_driver/rtl8821cu`（Realtek 8821CU USB 驱动）并自动打入 vendor_dlkm；`rk_wifi_ctrl.cpp` 增加 RTL8821CU 识别/模块/Realtek HAL（8.32） | 用户确认 WiFi 能搜到热点；系统 `Wifi is enabled` + 扫描结果正常 |
| 无线 | USB 蓝牙 RTL8821C（同网卡） | 新增 `external/rtk_btusb` 内核模块（5.10 适配、ioctl 对齐、GET_USB_INFO copy_to_user）；主line `btusb` 增加 `ignore_realtek` 参数，本机 cmdline 设 `btusb.ignore_realtek=1`；`init.insmod.cfg` 加载 `rtk_btusb.ko`（8.33） | 用户确认蓝牙能正常打开并搜到设备；`dumpsys bluetooth_manager` state ON |
| USB | 开机状态下 micro-USB 拔插后电脑不再识别 | `&u2phy0_otg` 增加 `rockchip,dis-u2-susphy;` 禁止 OTG idle 挂起 PHY，使 UTMI `bvalid` 持续可检测 VBUS；删除临时 `usb_hotplug` 脚本/服务/拷贝规则（8.39） | 物理拔插首次 + 连续 2 次复测均自动重新枚举并恢复 adb，无重启；`/data/local/tmp/usb_replug.log` |
| 无线 | `wifi_hotplug` 共享路径 / SELinux 隔离 | 脚本迁入 `device/rockchip/rk3399/rk3399_t/`，service 移入 `init.rk3399.rc` 并加 `ro.product.device=rk3399_t` guard；新增 `sepolicy_vendor/wifi_hotplug.te` + `file_contexts`，service `seclabel u:r:wifi_hotplug:s0`（permissive）；撤销 common 改动（8.40） | overlay 验证服务启动机制（临时 `autosync` 标签）；最终 vendor CIL 静态确认；21:28 整包刷入后 `ps -AZ` 复测最终标签 |


### 0.4 已修复但待用户确认 / 待复测

| 项目 | 当前状态 | 怎么确认 |
|---|---|---|
| **拍照闪光灯（相机 App 内）** | 驱动已支持 V4L2 `FLASH` 模式 + `STROBE` 写 0x8f（8.21）；但相机 App 打开时 `vendor.camera-provider-2-4` 崩溃（signal 13），拍照闪光未验证 | 先修相机 provider 崩溃，再在相机里开闪光拍一张 |
| **录音/麦克风实际效果** | DT 路由已按原厂补全（micbias1/IN1P/IN2P/IN3P，3.12）；`tinycap` 采集数据非零，但实际录音机效果未确认 | 用系统录音机录一段回放/导出 wav 检查 |
| **震动实际震感** | HAL 已启用，`cmd vibrator_manager synced oneshot 800` 可驱动（3.5） | 用户实机感受触感/强度；`dumpsys vibrator_manager` 看服务 |
| **U-Boot logo / 关机充电动画 / 1% 档电池图标** | 已移植并编入 U-Boot+resource（4.3、3.13）；正常启动 logo 与 Recovery 切换均无白线（8.29/8.31 用户确认）；充电动画/1% 档电池图标待肉眼确认 | 关机插充电器看充电动画与百分比 |
| **断电池重接自动校准** | 自动兜底逻辑（`dsoc<=0 && 电压>=3500mV` 自动按电压重算）已编入 #134+；手动 `echo o` 已验证；**最终固件上断电池重接场景未复测** | 最终包上模拟/实际断电池重接，确认不再长时间显示 0% |
| **清数据首次开机默认语言/时区** | 固件默认值与框架兜底均已编入；当前设备是旧 `/data`（曾持久化过 GMT）已手工改回 Asia/Shanghai | 清 `/data` 或新机首启：确认界面简体中文、时区 Asia/Shanghai、logcat 无 `persist.sys.timezone is not valid ... setting to GMT` |
| **性能/流畅度** | 60Hz 是面板上限；已调 power HAL 下限（GPU 800MHz/CPU policy4 1008MHz）但提升有限（3.11） | 可选：设备上 `wm size 1280x1707; wm density 266`（掉帧约 3%），注意文字略糊，默认未开启 |
| **耳机插入检测/自动切换** | 未启用（`rt5651_set_jack` 在 simple-audio-card 下不工作，4.2） | 若需求包含耳机，需单独实现；当前无自动切换 |
| **息屏渐暗闪烁** | 面板上限，用户已明确不修 | 无需处理 |

### 0.5 已解决（原遗留）：USB 大口设备/闪屏、Recovery 白线、USB 无线网卡（WiFi+蓝牙）
- **TTL 串口地环路导致连电脑时闪屏/USB-A 掉线**：拔掉 TTL 串口线后完全正常（用户确认；详见 8.29）。
- **Recovery 切换白线**：recovery 保留 `pwm_bl.quiescent=1`，由 recovery init 等服务就绪后打开背光（8.31；用户确认“白线没了，菜单正常显示”）。
- **USB 无线网卡 1：RTL8821CU（0bda:c820，WiFi+蓝牙）**：新增 `8821cu` WiFi 驱动 + 芯片识别（8.32）；新增 `rtk_btusb` + `libbt-vendor-realtek` 蓝牙方案（8.33）；用户确认 WiFi 搜到热点、蓝牙可打开并搜到设备。
- **USB 无线网卡 2：RTL8188EU（0bda:8179，单频 2.4G 纯 WiFi）**：新增 `8188eu.ko` 并适配 5.10/clang（8.35）；系统自动加载并扫描到多个 2.4G 热点。
- **开机状态下 USB 拔插不识别**：根因为 OTG idle 时 PHY 被挂起无法检测重新插入；`&u2phy0_otg` 加 `rockchip,dis-u2-susphy;` 后实测拔插自动恢复，临时 `usb_hotplug` workaround 已删除（8.39）。
- **`wifi_hotplug` 产品隔离与 SELinux**：脚本/服务迁到 `rk3399_t` 私有路径与 `init.rk3399.rc`，新增 `u:r:wifi_hotplug:s0` 专用 permissive 域及文件上下文（8.40）。

### 0.6 2026-12-21 UI 卡顿 / 性能排查进展（未完成，先读；详细版见 `docs/11-性能卡顿排查交接.md`）

**结论摘要**

- 用户已刷入 12-21 09:04 开发整包并反馈 UI 卡顿、App 切换不流畅；**尚未修完，没有含性能修复的新整包，未重新刷机**。
- 已定位并修改 3 处 HWC/RGA 源码（`patches/03-perf-hwc-rga.patch`，未入任何整包）：
  1. `drmcrtc.cpp`：`ALPHA_SCALE` 属性不存在时回退读 `FEATURE` 位图（`feature_property_.set_feature("ALPHA_SCALE")`，bit0=ALPHA_SCALE），失败才 `can_alpha_scale_=false`。实机确认旧的每帧 `alpha scale is not support...go to GPU GLES at line=3021` 回退消失。
  2. `RockchipRga.cpp`：构造时最多等 60×50ms `/dev/rga`；`RkRgaInit()` 成功判断由 `ret == 0` 改为 `ret == IM_STATUS_SUCCESS || ret == IM_STATUS_NOERROR`。实机确认 `rga_api version 1.9.3_[2]`、`HWC: isSupportRkRga=1 (display 1)`，composer `/proc/PID/fd` 有 `-> /dev/rga`。
  3. `hwcomposer.cpp` / `drmdisplaycompositor.cpp`：`is_use_gles_comp()` 中 `transform_normal > 0 && !isSupportRkRga()` 才回退；`hwc_prepare` 对所有 `transform != kRotate0` 的层 `ApplyPreRotate`；`PrepareFrame` 的 `RkRgaFlush()` 条件放宽到任意旋转层。已编入 `hwc_new4.so`（`d68423b62ad3704474fc1b60bed194dd`，537,808 字节）；首页可设备合成（`usesDeviceComposition=true`）。**但当前 `rotation=1`/临时 `rotation=0` 层表 Transform 全为 0，Wallpaper 不再 ROT_90，RGA 旋转路径日志计数为 0，旋转普通层场景未复现，未端到端验证。** 另外 `is_use_gles_comp` 开头的一次性 `ALOGE("HWC: isSupportRkRga=...")` 是调试日志，发布前应移除/降级。
- 当前构建产物（服务器 `out/target/product/rk3399_t/vendor/`，未打包）：`lib64/librga.so` `46b6e7879a0d3432374ee7eac1a5b917`（196,744 字节，注意用 `m -j16 librga.vendor` 才会更新 vendor 产物）；`lib64/hw/hwcomposer.rk30board.so` `d68423b62ad3704474fc1b60bed194dd`（537,808 字节）。备份在 `/home/steven/backup_perf/`（`hwcomposer.cpp.pre_rot.bak`、`drmdisplaycompositor.cpp.pre_rot.bak`、原始 `drmcrtc.cpp`/`RockchipRga.cpp` 副本）。

**重大新发现（未解核心）**：在临时 bind-mount 新 HWC/librga 的设备上，交替 3 轮 launcher 滑动基准（`vendor.hwc.log=0`、`user_rotation=1`、4×1500ms swipe、`dumpsys gfxinfo com.android.launcher3`，脚本 `analysis/2026-12-21-perf/bench_ab_final.sh`）：

| 轮次 | policy / 合成模式 | 总帧数 | Janky | 50th | 90th | Slow UI | Slow issue draw | 50th GPU |
|---|---|---|---|---|---|---|---|---|
| A1 | 6 / `usesDeviceComposition=true` | 297 | 90（30.30%） | 42ms | 65ms | 56 | 88 | 14ms |
| B1 | 0 / `usesClientComposition=true` | 385 | 4（1.04%） | 21ms | 23ms | 0 | 4 | 6ms |
| A2 | 6 / 设备合成 | 312 | 76（24.36%） | 40ms | 57ms | 60 | 76 | 13ms |
| B2 | 0 / GPU 合成 | 387 | 4（1.03%） | 21ms | 23ms | 0 | 4 | 6ms |
| A3 | 6 / 设备合成 | 309 | 82（26.54%） | 38ms | 61ms | 50 | 82 | 13ms |
| B3 | 0 / GPU 合成 | 390 | 4（1.03%） | 21ms | 24ms | 0 | 4 | 6ms |

- 更早 1800ms 长滑同样：policy=6 Janky 28.21%/50th 44ms，policy=0 Janky 1.52%/50th 22ms；Settings 列表中两种模式都流畅（设备 0.74%/11ms，GPU 0.38%/14ms）。
- 单次 2×1200ms 手势 framestats（原始文件在 `analysis/2026-12-21-perf/framestats_*.txt`，解析脚本 `analyze_fs.py`）：设备合成 50.1fps、错过 deadline 22/120、Vsync→HandleInput 10.77ms、DequeueBufferDuration 14.10ms、IssueDC→Swap 16.59ms、Swap→FrameCompleted 11.67ms、IntendedVsync→FrameCompleted 55.26ms；GPU 合成 59.9fps、1/120、5.98ms、9.45ms、12.51ms、5.91ms、39.77ms。两种模式下 App UI 线程工作都仅约 1～2ms；`FrameCompleted`/`GpuCompleted` 来自 SurfaceControl acquire stats（SF 锁存/消费时刻），所以差异是**设备合成模式下 SF/HWC 消费应用 buffer 更慢、BufferQueue 反压更重**，不是 App CPU/GPU 慢、也不是降频（GPU 固定 800MHz、A72 min 1008MHz，~43°C，load ~0.1–1）。
- 设备合成层表（亮屏回桌面）：4 层全 DEVICE——`Wallpaper BBQ wrapper#69`、`QuickstepLauncher#225`、`StatusBar#70`、`Taskbar#95`；Transform 全 0；无 `go to GPU GLES` 回退原因；无 RGA 日志。静置约 3s 后 SurfaceFlinger 显示回到 `usesClientComposition=true`（疑 `RK_INVALID_REFRESH` 静态屏优化，未查）。早先曾出现 77 条 `too many rotate layers,go to GPU GLES at line=1964` 与 Wallpaper ROT_90（1963×1472 横向 crop→1536×2048），12-21 中午未复现；有旋转层场景时需重新验证。
- 因此**不能把“设备合成已打开”当成卡顿已修复**，也不能贸然把 `policy=0` 当根因修复（它是绕过；优点实测 1% jank/60fps，代价是 GPU 负载/功耗/发热、视频 overlay 等需评估）。`vendor.hwc.compose_policy` 每次 prepare 用 `property_get` 读取，运行时可 `setprop` 切换：`<=0` 全 GPU；`1` 主屏 overlay/外接 GPU；`2` 外接 overlay/主屏 GPU；其它全 overlay。

**下一步排查建议（给接手的 AI）**

1. 先抓 trace：设备有 `/system/bin/atrace`、`/system/bin/perfetto`；抓 3~5s 滑动（`gfx view sched freq input wm`），对比 policy=6/0 下 SurfaceFlinger 主线程、`android.hardware.graphics.composer@2.1-service` 的 HWC binder 线程 / `worker` / `frame-worker` 阻塞点（`presentDisplay`、`FrameWorker::QueueFrame`、`QueueComposition`）。
2. 重点怀疑（均在 `hardware/rockchip/hwcomposer/drmhwc/`）：
   - `drmdisplaycompositor.cpp` `DRM_DISPLAY_COMPOSITOR_MAX_QUEUE_DEPTH=1`，`QueueComposition()`/`FrameWorker::QueueFrame()` 在队列满时 cond_wait；`ApplyFrame()` 串行 CommitFrame/swap/SignalCompositionDone。可实验调大队列深度等；
   - `CommitFrame()`（~1270 行）对每个 plane `sync_wait(layer.acquire_fence, 1500)`：设备合成要等 4 个 app 层（各自是 App GPU 完成 fence），GPU 合成只有 1 个 client target 层且 SF 已等过；判断是否把 FrameWorker 串行化/延迟提交（根治方案可能是把 acquire fence 作为 DRM atomic IN_FENCE_FD，而非在 HWC 线程阻塞等，注意内核支持情况，勿直接删等待造成撕裂）；
   - release fence 时序：`drmdisplaycomposition.cpp` 的 sw_sync timeline release fence 在下一帧 `ApplyFrame` 替换 `active_composition_` 时才 `SignalCompositionDone()`；配合 `NUM_FRAMEBUFFER_SURFACE_BUFFERS=3` 可能让 app 更晚拿到可用 buffer，导致吞吐降到 ~50fps；需量测 release fence 实际信号时间；
   - 每帧 `hwc_prepare`/`hwc_set` 开销：`is_use_gles_comp()` 每帧多次 `property_get`、`SetLayers`/`Plan`/`DisableUnusedPlanes`/`UpdatePropertys`/`vop_bw_fd_` 写入、`drmModeAtomicCommit(...ALLOW_MODESET)`、HWC2On1Adapter validate/present 往返；
   - VOP 多平面：4 平面全开（含 Wallpaper 缩放、Taskbar 可疑几何 1536×272→200×2048），对比隐藏 Taskbar/StatusBar/壁纸层或单层场景；查滑动时 dmesg 是否有 VOP 错误（此前偶见 `VOP0-win0-0 is invisible...`）。
3. 已有调试开关：`setprop vendor.hwc.time 1` 会打印 `commit use time=%ld ms`（`hwc_debug.h` 的 `PRINT_TIME_START/END`，留意该日志由 `ALOGD_IF(1)` 直接输出）；`setprop vendor.hwc.fps 1` + `vendor.hwc.log 2` 打印 HWC fps；`vendor.hwc.msleep=<ms>` 可在 commit 前注入延时（排查用，勿发布）。`vendor.hwc.log` 全开很慢，性能测试时保持 0。
4. 排除 `wifi_hotplug.sh` 周期 JVM 干扰：当前脚本（12-21 09:04 起为降低负载已从每 1s 改为健康时每 10s / 重试 3s）在有 NIC 时仍周期执行 `settings get global wifi_on` 与 `cmd wifi status`（均拉起 app_process/JVM）；可临时 `stop wifi_hotplug`（测完 `start wifi_hotplug`）对比，或长期改为事件驱动/更轻探测。
5. 最终整包前必须补的验证：冷启动（无 bind mount）确认 `isSupportRkRga=1`、`/dev/rga` fd；用真正旋转层场景验证 RGA 预旋转（无 `too many rotate layers`/`rgaRotateScale error`/`Failed to prepare rga buffer`、方向颜色正常、性能不退化、关注 `RkRgaFlush` 开销）；`wifi_hotplug` 在最终包的 SELinux 域/冷启动/热插拔/用户关 WiFi 行为；回归相机/闪光灯/充电灯/手电筒/USB 拔插/Recovery；用户刷入最终包确认手感。

**当前设备状态（2026-12-21 13:40）**：已刷 12-21 09:04 包，`ro.build.date=Mon Dec 21 09:01:32 CST 2026`、`user_rotation=1`、`vendor.hwc.compose_policy=6`、`vendor.hwc.log=0`；`/vendor/lib64/librga.so` 与 `/vendor/lib64/hw/hwcomposer.rk30board.so` 临时 bind 到 `/data/local/tmp/librga_vendor_new.so`（`46b6...`）与 `/data/local/tmp/hwc_new4.so`（`d684...`），文件标签分别为 `same_process_hal_file`/`vendor_file`，`/vendor` 仅 260M 且 100% 满，不能直接 cp；`reboot` 清除绑定恢复 09:04 原包二进制（HWC `20e2dbbd...`、librga `513b0c07...`）。`wifi_hotplug` 服务 running（root），SELinux Permissive，样本窗口无 `scontext=u:r:wifi_hotplug` 拒绝。本地 PC `C:\Users\Steven\AppData\Local\Temp\opencode\` 有 `hwc_new4.so`、`librga_vendor_new.so`、`ssh.py`/`push.py`/`pull.py`（含凭据，勿公开）与测试脚本；仓库内 `analysis/2026-12-21-perf/` 有原始数据与脚本。

### 0.7 未实测 / 已知限制
- **GPS**：未实测（4.4）。`/dev/ttyS3` 存在、GNSS 服务运行；需室外定位并看 `logcat -b all | grep -i gnss` 是否有 NMEA。
- **USB 网卡 / 蓝牙**：RTL8188EU（0bda:8179）与 RTL8821CU（0bda:c820，WiFi+蓝牙）已支持并实测；支持热插拔/换卡。其它未验证的 USB 网卡型号见准出包 `docs/05-USB网卡与蓝牙支持.md`。
- **耳机插入检测/自动切换**：未启用（4.2）。
- **开机 U-Boot logo 白线/斜纹**：未完全根治（4.8）；`pwm_bl.quiescent=1`（boot_fix3 起）作为缓解，最终是否还有斜纹待用户肉眼确认。
- **息屏渐暗闪烁**：面板上限，用户明确不修。
- **`cm01-rk3399`**：不得破坏；新产品级配置只加在 `rk3399_t`。如果修改了共享文件，需要在提交说明和下一版验证中注明。

### 0.8 给下一个 AI 的最短行动顺序
1. 读 0.6 节 + `docs/11-性能卡顿排查交接.md` + 8.38~8.41；服务器 `steven@<build-server>:2022`，密码 `<redacted>`，设备 `adb -s 2f57e3e5f9d2e06 root`。
2. 当前设备是 12-21 09:04 整包 + 临时 bind-mount 新 librga/HWC（重启清除）；**没有**包含性能修复的整包；服务器 `/home/steven/update_final_1r1b-m10.img` 也是 12-21 09:04 包（MD5 `4b6e33f57a063b92fea26faea1af4a9e`），12-20 21:28 发布版整包文件已被覆盖。
3. 首要任务：按 0.6 节查清“设备合成（policy=6）为什么比 GPU 合成（policy=0）慢”，并修复/验证 Launcher 滑动流畅度；构建模块用 `m -j16 hwcomposer.rk30board` 与 `m -j16 librga.vendor`（不是 `librga`），全量重打用 `/home/steven/build_full_firmware.sh`。
4. 修复后重新全量打包，记录新 MD5/大小/分区 MD5/模块 MD5，更新本文件、`docs/11`、`docs/02/06/08/09`、README/CHANGELOG、`firmware/` 校验与发布资料，并同步脱敏版 `docs/HANDOVER-1r1b-m10-Android13.md`（2 行头 + 3 处替换：服务器地址→`<build-server>`、密码→`<redacted>`、hostkey→`<ssh-hostkey>`）。
5. 刷入最终包做冷启动验证：HWC/RGA、wifi_hotplug 域与热插拔、相机/闪光灯/充电灯/手电筒/USB 拔插/Recovery 回归；再由用户确认 UI 手感及 0.4 剩余体验项。
6. 每次修复后更新本文件（8.42+）并重新全量打包记录校验值。

---

## 1. 硬件与目标

- 设备：E人E本 M10，CPU RK3399，PMIC RK818，Android 13（Rockchip 5.10 BSP）
- 屏：1536x2048 竖屏，8 lane 双通道 MIPI DSI（4+4），246 MHz，HVL 时序 1953x2109
  - DSI0 = master（物理右半），DSI1 = internal slave（物理左半）
- 触摸：FocalTech FTS（i2c5 0x38）；电磁笔：Wacom EMR（i2c3 0x09）
- 代码仓库：`~/rk-board-dev/android13/rk-android13/`（在编译服务器上）
- 变体要求：`1r1b-m10` 是新变体，**不能破坏已有的 `cm01-rk3399`**（共享部分改动要谨慎）

## 2. 编译服务器 & 工具

- SSH：`steven@<build-server>:2022`，密码 `<redacted>`
- hostkey：`<ssh-hostkey>`
- Windows 工具：`C:\Program Files\PuTTY\plink.exe` / `pscp.exe`
- adb：`D:\Application\platform-tools-latest-windows\platform-tools\adb.exe`，serial `2f57e3e5f9d2e06`
  - 每次重启后要 `adb root`（默认 shell 变非 root）
- 坑：
  - plink 远程 shell 会吃掉双引号/括号/`|`，复杂命令用**单引号字符串**并避免多词 pattern；复杂脚本用 pscp 传上去再跑。
  - PowerShell 里 `$pid` 是只读变量；adb shell 里尽量别用 `->`（会被当重定向）；PowerShell 双引号里 `$(...)` 会被本机先展开，复杂 adb 命令写成 .sh 推到设备上跑。
  - **内核必须用 AOSP 预编译 clang 链接**：`export PATH=$PWD/prebuilts/clang/host/linux-x86/clang-r450784d/bin:$PATH`，否则系统 lld 会报 `R_AARCH64_ABS32 ... __crc_*` 错。

### 2.1 构建路径（重要）

```bash
cd /home/steven/rk-board-dev/android13/rk-android13
K=kernel-5.10
export PATH=$PWD/prebuilts/clang/host/linux-x86/clang-r450784d/bin:$PATH
TC="ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- LLVM=1 LLVM_IAS=1"
```

- **只改 DTB（最快，3-5 分钟）**
  ```bash
  cd $K
  rm -f arch/arm64/boot/dts/rockchip/rk3399/1r1b-m10.dtb
  make $TC rockchip/rk3399/1r1b-m10.dtb -j16
  bash scripts/mkimg --dtb rk3399/1r1b-m10.dtb        # 生成 resource.img/boot.img/zboot.img
  cd ..
  cd u-boot && ./scripts/pack_resource.sh ../$K/resource.img >/dev/null && cp resource.img ../$K/resource.img && cd ..
  source build/envsetup.sh >/dev/null 2>&1; lunch rk3399_t-userdebug >/dev/null 2>&1
  make bootimage recoveryimage -j16
  ./build.sh -u
  ```
- **改内核驱动**：先 `cd $K && make $TC Image -j16`，然后**必须把 Image 拷到 Android 输出**：
  `cp -f $K/arch/arm64/boot/Image out/target/product/rk3399_t/kernel`
  （注意：`out/target/product/rk3399_t/kernel` 是**文件**不是目录！）
  再 `make bootimage recoveryimage -j16` → mkimg/pack → `./build.sh -u`。
  **教训：只跑 `./build.sh -u` 不会更新内核 Image 和 recovery.img，之前有多次“改了没生效”就是这个原因。**
- **改 Android（HAL / overlay）**：
  ```bash
  source build/envsetup.sh && lunch rk3399_t-userdebug
  ./build.sh -A      # make -j16 + 打包 system/super
  ./build.sh -u      # 重打 update.img（会带上之前已生成在 out/ 的 boot.img/recovery.img）
  ```
  - `./build.sh -A -u` 在 `nohup` 非交互 shell 里没有 lunch 环境会退化成 aosp_arm，**必须先 source + lunch**。
  - **PRODUCT_PACKAGE_OVERLAYS 在 Android 13 里会变成 runtime RRO**：
    `out/target/product/rk3399_t/product/overlay/framework-res__auto_generated_rro_product.apk`
    → 设备上 `/product/overlay/...apk`。**只推 framework-res.apk 没用！**
  - 设备上实际的音频 HAL 是 **32 位** `/vendor/lib/hw/audio.primary.rk30board.so`（`ro.hardware=rk30board`），
    `/vendor/lib64/hw/...` 那份没有被加载（可用 `/proc/<pid>/maps` 确认）。
- **快速验证（不用整包刷机）**：
  - 设备已 root：`adb push boot.img /data/local/tmp/` → `dd if=/data/local/tmp/boot.img of=/dev/block/by-name/boot bs=4096` → `sync` → `adb reboot`。
    `BOARD_AVB_ENABLE := false`，可以只刷 boot。
  - system/vendor 单文件：`adb remount`（overlayfs，重启后失效，每次重启后要重新 remount）→ `adb push` → `restorecon` → 重启/重启服务。
- 产物：`rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-<时间>.img`，给用户前 `md5sum` 并核对 DTB 内容。
- 校验 DTB：`./scripts/dtc/dtc -I dtb -O dts arch/arm64/boot/dts/rockchip/rk3399/1r1b-m10.dtb`

---

## 3. 已修复的问题（怎么改的）

### 3.1 显示左右两半互换
- 现象：左半显示右半内容，反之亦然。
- 修复：`&vopb { rockchip,dual-channel-swap; };`（VOP SYS_CTRL bit17 data01_swap=1）。
- 参考：主线 `rk3399-m10-full.dts` 的 `eben,dsi-data01-swap` + `m10-vop-data-swap.patch`（同样设 bit17）。
- 验证：`cat /sys/kernel/debug/dri/0/regs` 第 0x08 字 = `0x20829808`（bit17=1）。
- 位于 `1r1b-m10-board.dtsi` 的 `&vopb`。

### 3.2 触摸位置/点按不对
- 根因：瑞芯微私有补丁 `frameworks/native/services/inputflinger/reader/mapper/TouchInputMapper.cpp` 的
  `getporpSystemRotate()` 读 `ro.surface_flinger.primary_display_orientation`，**属性缺失时默认 `ORIENTATION_270`**，把触摸整体旋转 270°。
- 修复：在 `device/rockchip/rk3399/rk3399_t/rk3399_t.mk` 里
  `PRODUCT_PROPERTY_OVERRIDES += ro.surface_flinger.primary_display_orientation=ORIENTATION_0`
  （不能写进 BoardConfig，product 变量在 BoardConfig 里是只读的，会报 kati 错误）。
- 验证：`dumpsys input | grep InputDeviceOrientation` 应为 0；四角 getevent 坐标 = 1280 映射正确（raw 0..1536 x 0..2048）。

### 3.3 显示时钟 / 闪烁排查中得到的几个“不能动”的结论
- **`&vopb` 的 assigned-clocks 不能去掉**（`1r1b-m10.dts`）：
  ```
  assigned-clocks = <&cru DCLK_VOP0_DIV>, <&cru DCLK_VOP0_FRAC>, <&cru DCLK_VOP0>;
  assigned-clock-parents = <&cru PLL_CPLL>, <0>, <&cru DCLK_VOP0_FRAC>;
  assigned-clock-rates = <800000000>, <246000000>, <246000000>;
  ```
  去掉后内核会自己把 CPLL 设成 246MHz，配合 U-Boot 点屏会出现**左半花屏/右半黑屏**。
  恢复后显示正常。
- 面板初始化序列用原厂值：`11, 51 ff, 55 02, 53 2c, 29`，延时 25/20/30/20。

### 3.4 闪屏（之前的结论：电磁笔 EMR 干扰）
- 现象：整屏快速一亮一暗，recovery 的“清空数据”界面也闪。
- 排除过程（均已实测无效）：
  - GPU 锁 200MHz、VPG 内部彩条（不经过显存）→ 仍闪
  - 像素时钟、刷新率、背光 PWM 100%、拔 USB、面板 CABC/DD、lane-rate → 都闪
  - 面板 GPIO、供电轨稳定；VOP 无 underrun、无 IOMMU 缺页
- 关键线索：电磁笔往屏上一放就不闪；笔停掉（保持复位）后 Android 完全不闪
  → 判定为电磁笔 EMR 线圈扫描对屏的干扰。
- **v55 之后（新发现，2026-12-15）**：电磁笔驱动改成轮询后，**用户反馈屏幕已经不闪了**（笔可用 + 不闪同时成立）。
  推测：之前是“没有消费数据/IRQ 悬空”时 EMR 处于某种空闲扫描状态干扰最大；驱动持续读取报告后 EMR 工作状态改变。
  **请继续让用户观察**（例如长时间不用笔、休眠唤醒后是否复现）。

### 3.5 震动马达
- 引脚：原厂 DTB `vibrator { compatible="rk-vibrator-gpio"; vibrator-gpio = <&gpio4 0x1A 1>; }` → **gpio4 pin 26**（不是 30）。
- 极性：**GPIO_ACTIVE_HIGH**（低有效会导致开机一直震）。
- 现状（v54）：`gpios = <&gpio4 26 GPIO_ACTIVE_HIGH>`；驱动 gpio-vibrator + timed_output，sysfs：
  `echo 600 > /sys/class/timed_output/vibrator/enable` 实测能震（gpio-154 拉高）。
- **v60 已加 HAL**：树里自带 Rockchip AIDL vibrator HAL（`hardware/rockchip/vibrator_aidl/`，写
  `/sys/class/timed_output/vibrator/enable`，sysfs 节点权限已是 `system:system 0664`、label `sysfs_vibrator`）。
  原先 `device/rockchip/common/modules/vibrator.mk` 由 `BOARD_ROCKCHIP_VIBRATOR := true` 控制，但
  `envsetup.mk` 里 `product_config.mk` 在 `board_config.mk` 之前处理，BoardConfig 里设它没用。
  修复：在 `device/rockchip/rk3399/rk3399_t/rk3399_t.mk` 直接加
  `PRODUCT_PACKAGES += android.hardware.vibrator-service.rockchip`（cm01 若没有该 sysfs 节点，HAL 会报无震动器，无害）。
  验证：`dumpsys vibrator_manager` 出现 `VibratorController{...}`；`cmd vibrator_manager synced oneshot 800`
  日志显示 `Vibrator on for timeoutMs: 800` → `Vibrator off`（实际震感请用户确认）。

### 3.6 休眠
- 之前“不休眠”是因为调试时 `settings put system screen_off_timeout 3600000` + `svc power stayon true`。
- 已改回：`settings put system screen_off_timeout 120000`，`svc power stayon false`。
- 验证：`dumpsys power | grep -e mWakefulness -e mStayOn`，实测 `mWakefulness=Asleep` 正常。

### 3.7 其它（历史已确认）
- 充电 exttcon `fusb0 → u2phy0`、`rk818_cg_set_chrg_param` NULL 保护
- DMC devfreq 关闭，DDR 856MHz
- 性能：boot_completed 设 A72 policy4 min 1008MHz、GPU min 500MHz
- 摄像头 imx258/gc2375h；音频 rt5651 配置；音量键阈值按原厂 4.4；GPS uart3 9600 + BOARD_HAS_GPS

### 3.8 电磁笔（**v55 修复，用户已确认可用**）
- 现场证据（用自写工具 `/data/local/tmp/wtool`，源码 `/home/steven/wtool.c`）：
  - 驱动绑定后 `/proc/interrupts` 的 `wacom_i2c` 中断计数恒为 0；
  - sysfs 导出 gpio150（= gpio4 PC6，DT 里的 IRQ 脚）读值：**笔在屏上、笔远离、笔划动、复位/重发命令，全程恒为 1（高）**；
  - 但**直接对 i2c-3 0x09 发 QUERY(`04 00 33 02`)+THROW(`05 00`) 后，普通 19 字节读就能拿到完整报告帧**：
    `0f 00 02 21 a0 18 d3 16 2c 01 ...` → data[3]=status(bit5=prox, bit0=tip, bit1/4=侧键, bit2=橡皮)，
    data[4..5]=X，data[6..7]=Y，data[8..9]=压力(0..4095)。
  - **THROW 命令是进入上报模式的关键**：驱动 unbind 后不发命令，读到的帧全 0（`0a 00 02 00 00...`）；
    发一次 QUERY+THROW 后立刻就有笔数据。复位脚（gpio4 PC7=gpio151）拉低时 I2C 读失败（复位有效，低有效）。
  - 结论：**这颗 EMR 模组的 IRQ 线没有驱动/未接到 PC6（或输出未使能），只能轮询**。
- 修复（`kernel-5.10/drivers/input/touchscreen/wacom_i2c.c`，v55 内核 #112）：
  - 改为**轮询模式**：`delayed_work` 读帧，笔在范围内 8ms、空闲 25ms（模块参数 `poll_active_ms`/`poll_idle_ms`，`poll_active_ms=0` 回到原 IRQ 模式）；
  - 比较 data[3..9]（status/X/Y/pressure），没变化不上报，避免空转事件；
  - `__set_bit(INPUT_PROP_DIRECT, input->propbit)`：否则 Android 把设备归为 POINTER（鼠标光标），
    加上后 `dumpsys input` 显示 `Sources: TOUCHSCREEN | STYLUS`、`Touch Input Mapper (mode - DIRECT)`、`DeviceType: TOUCH_SCREEN`；
  - 保留 `touchscreen_parse_properties` + `touchscreen_report_pos`（inverted-y + swapped-x-y，X 0..11981、Y 0..15974 → 屏 1536x2048）；
  - suspend 停轮询，resume 重发 QUERY+THROW 再启动轮询；
  - 复位脚上电时序不变（拉低 10ms → 释放 100ms）。
- 验证：getevent 能看到 BTN_DIGI/BTN_TOUCH/ABS_X/ABS_Y/ABS_PRESSURE（约 50-70Hz 更新）；用户确认“笔迹正常”。
- 注意：驱动里 `input->open/close` 控制轮询启停，Android InputReader 开机就会 open。

### 3.9 音频（**v56/v57 修复，用户已确认外放有声**）
根因有三个，缺一不可：
1. **RT5651 没有 MCLK**：`1r1b-m10-board.dtsi` 的 `rt5651@1a` 缺 `clocks = <&cru SCLK_I2S_8CH_OUT>; clock-names = "mclk";`
   和 `pinctrl-0 = <&rt5651_hp_det &i2s_8ch_mclk>`。
   - 证据：`clk_summary` 里 `clk_i2sout` 的 enable count = 0；`pinmux-pins` 里 pin 128 (gpio4-0) 是 `(MUX UNCLAIMED)`（MCLK 没复用到引脚）。
   - 修复后：pin 128 归属 `1-001a ... function i2s0 group i2s-8ch-mclk`，码放 `rt5651_set_bias_level` 会 `clk_prepare_enable(mclk)`。
2. **音频 HAL 在没有 HDMI 声卡时直接失败**：
   - 日志：`alsa_route: card is -1` / `route_pcm_card_open() card -1 error!` / `invalid card num.`
   - 根因：`hardware/rockchip/audio/tinyalsa_hal/audio_hw.c` 的 `start_output_stream()` 里 HDMI 分支写死 `if (1)`，
     对 `adev->dev_out[SND_OUT_SOUND_CARD_HDMI].card`（本机没有 HDMI 声卡 → -1）调用 `open_pcm(-1, ...)` 返回 -EINVAL → 直接 return，
     后面的 SPEAKER（card 0）PCM 根本走不到。
   - 修复：`if (dev_out[HDMI].card == SND_OUT_SOUND_CARD_UNKNOWN) { /* skip HDMI */ } else if (1) { ...原 HDMI 代码... }`。
   - 注意：设备实际加载的是 **32 位** `/vendor/lib/hw/audio.primary.rk30board.so`。
3. **喇叭接在 LOUT 差分通路（不是 HPO）**：
   - 用 tinyplay + 手动 tinymix 测两条完整通路：低音 300Hz（HPO：53/55 → 79 → 85/86）用户听不到；高音 1800Hz（LOUT：53/55 → 69/74 → 75/76 → 83/84 → 87/88 + `LOUT DIFF`(2)）能听到。
   - 关键控制：`Stereo DAC MIXL DAC L1 Switch`(53)、`Stereo DAC MIXR DAC R1 Switch`(55) 必须开（DAPM 才会把 DAC L1/R1 上电）；
     `LOUT DIFF Switch`(2) 是 rt5651 驱动里已加的 `SOC_SINGLE("LOUT DIFF Switch", RT5651_LOUT_CTRL2, 15, 1, 0)`。
   - HAL 的 `rt5651_speaker_normal_controls` 里已经包含这些 LOUT 控制 + `LOUT DIFF Switch`（上一轮加的），MCLK 修好后 HAL 播放即有声。
   - `spk-con`（gpio-11，功放使能，高有效）只在播放时有高（`rt5651_mute → rt5651_enable_spk`），**空闲时是 lo 属正常**，不要误判为“功放没开”。
- 验证：Android 音乐应用播放 `/sdcard/Music/tone_long.wav`，播放中 `spk-con=hi`，寄存器 `061=9000 063=f8ba 066=2000`，用户确认有声。
- 录音/麦克风尚未验证（HAL 的 main_mic 路由用 BST2/IN2；原厂 4.4 的 DT routing 是 `"Mic Jack" → micbias1, IN1P, IN2P, IN3P`，当前 DT 只路由了 IN1P，测试录音时可能需要补全）。

### 3.10 长按电源弹出关机/重启菜单（**v57 修复，用户已确认正常**）
- 根因：Android 13 AOSP 默认 `config_longPressOnPowerBehavior = 5`（ASSIST，启动助手），本机没有助手应用 → 长按无反应；松手被当成短按 → 息屏。
- 修复：`device/rockchip/rk3399/rk3399_t/overlay/frameworks/base/core/res/res/values/config.xml` 加
  `<integer name="config_longPressOnPowerBehavior">1</integer>`（1 = GLOBAL_ACTIONS）。
  - 该 overlay 与 cm01-rk3399 共享；长按电源出关机菜单属于无害改进，不会破坏 cm01。
- **关键坑**：Android 13 会把 `PRODUCT_PACKAGE_OVERLAYS` 编成 RRO：`/product/overlay/framework-res__auto_generated_rro_product.apk`；
  直接替换 `/system/framework/framework-res.apk` 无效（资源仍为 5）。
- 验证：`cmd overlay lookup android android:integer/config_longPressOnPowerBehavior` → `1`；
  长按电源 ~1 秒出现 `ActionsDialog`（截图确认“关机 / 重启”两个按钮），用户确认“菜单正常”。
  （模拟按键：`sendevent /dev/input/event5 1 116 1; sendevent ... 0 0 0; sleep 1.2; ... 116 0; ... 0 0 0`，必须带 SYN。）

### 3.11 屏幕刷新率/流畅度（v58 调整，用户待确认）
- 事实：面板时序与原厂 4.4 完全一致（原厂 DTB：`clock-frequency=246000000`, `hactive=1536`, `vactive=2048`,
  hblank 180+180+57, vblank 20+24+17 → 1953x2109 → 59.68 Hz；lane-rate 804；dsi,flags 0xA03）。
  `dumpsys display`：`1536 x 2048, fps=60.000004`；`/sys/kernel/debug/dri/0/summary`：`clk[246000] real_clk[246000]`。
  **60Hz 就是这块屏的上限（和原厂相同），不是驱动把刷新率配低了。**
- 真正的问题是 GPU 渲染一帧太慢导致掉帧：`dumpsys gfxinfo com.android.launcher3 framestats` 解析显示
  UI 线程仅 1-3ms，而 render thread（IssueDrawCommandsStart→SwapBuffers）约 10-17ms，整帧 20-40ms → 约 5% 掉帧。
- 关键发现：**Rockchip power HAL（`hardware/rockchip/power_aidl/Power.cpp`）把 `init.rk3399.rc` 设的
  A72/GPU min_freq 又改回硬件最小值**：`ClusterInfo` 初始化时读 `cpuinfo_min_freq`/devfreq `min_freq` 存为 `_minFreq`，
  `setPerformance(false)`（LAUNCH/FIXED_PERFORMANCE 等 power hint 结束时）会把 `scaling_min_freq` 写回 `_minFreq`。
  所以之前 boot_completed 写的 policy4 min=1008000 过一会就变成 408000。
- v58 修复：
  1) `device/rockchip/rk3399/init.rk3399.rc`：boot_completed 把 GPU `min_freq` 写 800000000（power HAL 随后读到的 `_minFreq` 即 800MHz）；
  2) `hardware/rockchip/power_aidl/Power.cpp`：`ClusterInfo` 构造时把 `_minFreq` 下限设为 GPU 800000000、CPU `policy4` 1008000。
  验证：重启后及启动应用后 `gpu min=800000000 cur=800000000`、`cpu4 min=1008000`。
- 效果：launcher 滑动测试掉帧 5.8-6.4% → 约 5.2%（改善有限，GPU 本身在 1536x2048 下偏慢）。
- 可选的进一步手段（**未默认开启**，可在设备上试：`wm size 1280x1707; wm density 266`，恢复 `wm size reset; wm density reset`）：
  83% 分辨率渲染 + HWC 放大，掉帧 6.4% → 3.1%；代价是文字略糊。

### 3.12 麦克风录音路由（v58 补全，采集通路已验证有数据）
- 原 DT routing 只有 `"IN1P", "Mic Jack"`，缺原厂 4.4 的 micbias1/IN2P/IN3P；HAL 的 `rt5651_main_mic_capture_controls`
  用的是 BST2/IN2（`IN2 Boost=2`, `RECMIX* BST2`, `Stereo1 ADC MIX ADC1`），不补路由 DAPM 不会给 IN2P/BST2 上电。
- 修复：`1r1b-m10-board.dtsi` routing 按原厂 4.4 改为：
  `"Headphone Jack", "HPOL", "Headphone Jack", "HPOR", "Mic Jack", "micbias1", "IN1P", "Mic Jack", "IN2P", "micbias1", "IN3P", "micbias1"`。
- 验证：手动设 HAL main_mic 那组 tinymix + `tinycap` → rec.wav 非零（存在直流偏置/底噪）；实际录音效果待用户用录音机确认。
  （tinycap 的 `-t` 不是秒数，录制会一直写文件，测试后记得 `pkill tinycap` 删文件。）

### 3.13 关机充电百分比（1% 档电池图标，2026-12-16）
- 原厂关机充电只有一个电池图标来回动画，用户要看具体电量百分比。
- 修复：
  1. 用 PIL 生成 101 张 8bpp 灰度电池图 `battery_0.bmp`..`battery_100.bmp`（300x180，图标+大数字百分比），
     脚本 `D:\temp\e人e本\gen_battery.py`，输出到 `u-boot/tools/images/`。
  2. `u-boot/drivers/power/charge_animation.c`：`image[]` 表改成 101 项（soc 0..100），
     并把动画循环改成**只显示当前 SOC**（`show_idx = IMAGE_RECALC_IDX` 每次重新按 SOC 算），不再来回循环到 100%。
- 构建坑：这些图打进 `resource.img`（boot.img 的 second 段，U-Boot 从它读 logo/充电图）。
  `resource.img` 用内核 `scripts/resource_tool <dtb> logo.bmp logo_kernel.bmp` 打包，再用
  `u-boot/scripts/pack_resource.sh` 把 `tools/images/*` 追加进去；**改完 DTB 后必须重打 resource.img**，
  否则里面的 `rk-kernel.dtb` 是旧的（见 7 节坑：`make bootimage` 不重打包 resource，且 ninja 会缓存 boot.img，要 `rm out/.../boot.img` 强制）。
- 验证：`strings rockdev/Image-rk3399_t/boot.img | grep -c battery_` 应 >100。

### 3.14 USB 掉线（adb 息屏后断开）修复（2026-12-17）
- 现象：micro-USB/Type-C 连着，息屏一会儿 adb 掉线，必须重插线。这正是调试时 adb 频繁掉线的根因。
- 根因：`drivers/usb/dwc3/core.c` 的 `dwc3_probe` 对 rk3399 OTG 模式
  `pm_runtime_set_autosuspend_delay(dev, 100)`（100ms 自动休眠），空闲就 suspend → adb 断。
- 修复：把 100 改成 `-1`（禁用自动休眠），注释注明“keep the link awake so adb does not drop when screen off”。
- 验证：`cat /sys/class/udc/fe800000.usb/device/power/autosuspend_delay_ms` = `-1`。
  （运行时临时修法是 `echo on > /sys/class/udc/fe800000.usb/device/power/control`，重启失效。）

---

## 4. 剩余问题

### 4.1 电磁笔 IRQ（已改为轮询，功能 OK；可选优化）
- 现状：轮询 8/25ms，笔可用；CPU/总线开销很小（19 字节 @400kHz ≈ 0.5ms/次）。
- 硬件 IRQ 线实测不动作（恒高）。如果要做低功耗优化，可考虑空闲时进一步降频（如 50ms）或只在亮屏/需要时轮询。
- 待观察：长时间不用笔/休眠唤醒后是否仍不闪屏、笔是否仍正常（resume 已重发 QUERY+THROW）。

### 4.2 录音/麦克风（路由已补、采集有数据；实际录音效果待用户确认，见 0.4）
- 播放已 OK。录音：`tinycap`/录音机测试；检查 `rt5651_main_mic_capture_controls`（BST2/IN2）
  与 DT routing（补 `"IN2P", "Mic Jack"` 等，参考原厂 4.4：`Mic Jack ← micbias1, IN1P, IN2P, IN3P`）。
- 耳机插入检测（`rt5651_set_jack`）在 simple-audio-card 下未启用，暂无耳机/喇叭自动切换。

### 4.3 U-Boot logo / 充电动画 / 关机充电（**v59 已移植，开机/接管已验证，显示效果待用户确认**；2026-12-19：已内置最终包，仍待肉眼确认，见 0.4）
- v59 改动（`u-boot/`）：
  1) `arch/arm/dts/rk3399-1r1b-m10.dts` 追加显示节点：
     - `&mipi_dsi { compatible = "rockchip,rk3399-mipi-dsi"; status = "okay"; panel@0 {
       compatible = "simple-panel-dsi"; reg = <0>; backlight = <&backlight>;
       reset-gpios = <&gpio3 8 GPIO_ACTIVE_HIGH>; avdden-gpios = <&gpio2 27 ...>; aveeen-gpios = <&gpio2 28 ...>;
       延时 25/20/30/20、`dsi,flags=<0xA03>`、`dsi,format=<0>`、`dsi,lanes=<8>`、init 序列 11/51 ff/55 02/53 2c/29、
       timing 246MHz 1536x2048（与内核 DT/原厂 4.4 相同） }; };`
       （dsi 节点在 rk3399.dtsi 里 compatible 是 `rockchip,rk3399_mipi_dsi` 下划线，只匹配未编译的 legacy 驱动；
        DRM 的 `dw_mipi_dsi.c` 匹配连字符版本，所以板级 DTS 里覆盖了 compatible。）
     - 新增 `dsi1: dsi@ff968000`（slave DSI，节点名必须是 `dsi@ff968000`，`dw_mipi_dsi` 在 lanes>4 时按名查找并设双通道）；
     - `backlight`（`pwm-backlight`，pwm0，255 级，default-brightness-level=32，U-Boot 已有 CONFIG_BACKLIGHT_PWM）；
     - `/ { aliases { dsi0 = &mipi_dsi; dsi1 = &dsi1; }; };`（`&aliases` 无 label，会报 Label or path aliases not found）；
     - `&vopb { status = "okay"; rockchip,dual-channel-swap = <1>; }`（注意 U-Boot 用 `ofnode_read_u32_default` 读，
       必须写成 `= <1>`，布尔写法读出来是 0）；
     - `&display_subsystem { route { route_dsi: route-dsi { status = "okay"; logo,uboot = "logo.bmp";
       logo,kernel = "logo_kernel.bmp"; logo,mode = "center"; charge_logo,mode = "center"; connect = <&vopb_out_mipi>; }; }; };`
  2) `drivers/video/drm/rockchip_panel.c`：新增 `avdden-gpios`/`aveeen-gpios` 支持（prepare 时拉高、unprepare 拉低），
     因为 U-Boot 的 CONFIG_GPIO_HOG 没开且一个 hog 节点只支持一个 gpio。
  3) 构建：`./build.sh -U`（会 make distclean 重编 U-Boot）→ `u-boot/uboot.img` 同时被拷到 `rockdev/Image-rk3399_t/`。
     设备上 `dd if=uboot_new.img of=/dev/block/by-name/uboot bs=4096`（uboot 分区 mmcblk2p2，4MB）。备份：
     `D:\temp\e人e本\uboot_old_v57.img`（旧 U-Boot），新 U-Boot `uboot_v59_display.img` md5 `cdf20b5bc6fb3929d9d1044764aa9b0d`。
- 实测（v59）：刷入新 U-Boot 后设备 15s 内正常进 Android，内核显示状态与之前一致（1536x2048p60/246MHz，截图正常无花屏）。
  但串口日志显示 **U-Boot 仍无显示**：`rockchip_vop_probe clk_set_defaults failed -2` → `Warn: can't find crtc driver -2` → VOP 没 probe → 无 logo/充电动画。
- **v61 根因与修复（2026-12-16 早）**：Rockchip U-Boot 在 `board_late_init` 前把 `gd->fdt_blob` 换成了 **kernel DTB**
  （`arch/arm/mach-rockchip/board.c:924`，`rk-kernel.dtb` 读入后 `gd->fdt_blob = fdt_addr_r`），显示驱动读的是内核 DT。
  内核 DT 的 `vop@ff900000` 带 `assigned-clocks/parents/rates = <DCLK_VOP0_DIV/FRAC/DCLK_VOP0>`，
  其中 DIV/FRAC 在 U-Boot `clk_rk3399.c` 里不存在 → `clk_set_default_parents` 里 `clk_get_by_indexed_prop` 返回 -ENOENT(-2)
  → `rockchip_crtc.c` 的 `rockchip_vop_probe` 直接 `return ret` → VOP 不 probe。所以 v59 的 U-Boot DTS 改动其实没被显示栈用到
  （内核 DT 里已有 dsi/panel/backlight/route-dsi 全部节点）。
  v61 改 U-Boot 三处：
  1. `drivers/video/drm/rockchip_crtc.c` `rockchip_vop_probe`：`clk_set_defaults()` 失败只 debug 不返回（子节点同理）；
  2. `drivers/video/drm/rockchip_display.c`：`rockchip,dual-channel-swap` 同时支持布尔写法（内核 DT 是 `rockchip,dual-channel-swap;`，
     U-Boot 原来用 `ofnode_read_u32_default` 读出来是 0 → 不交换左右）；
  3. `drivers/video/drm/dw_mipi_dsi.c`：内核 DT 是 `dsi,lanes=<4>` + DSI 节点 `rockchip,dual-channel = <&dsi1>`（每通道 4 lane），
     U-Boot 原逻辑只在 `lanes > 4` 时启用双通道 → 增加 `|| dev_read_bool(conn->dev, "rockchip,dual-channel")`，
     且仅当 lanes>4 时才 `dsi->lanes /= 2`。
  - 结果：v61 的 `uboot.img` md5 `fb4f5d30c24618c89736b15d15644c74`，update.img `update-1r1b-m10-android13-lcd-20261216-074111.img`
    md5 `2508c7055d8ca872a4f9f0d72dcb52a1`。**需刷机后看串口日志确认没有 `can't find crtc driver`，并看屏幕 logo/充电动画。**
  - 注意：U-Boot 用内核 DT 时 panel 的 `reset-gpios/avdden-gpios/aveeen-gpios` 来自内核 DT（v58 的 DTB 已有 `avdden-gpios/aveeen-gpios`），
    U-Boot 的 `rockchip_panel.c` 已打补丁支持这两个 GPIO。
- 充电逻辑（`drivers/power/charge_animation.c`）：`uboot-charge-on=<1>` 且开机时检测到充电（RK818 报 USB_CHARGER）
  → 进充电动画循环（battery_0..5/battery_fail.bmp 来自 resource.img）；短按电源开/关屏；**长按电源**（电量/电压够）退出充电并启动 Android；
  **拔掉充电器 → 直接关机**（`sys_shutdown`）；插 USB 从 Android 里 `adb reboot` 属正常重启，不进充电动画。
  若 RKDevTool 刷完重启后停在充电动画，长按电源即可进系统。
- 内核 `1r1b-m10.dts` 仍有 `/delete-property/ logo-memory-region;`，内核 drm-logo 不可用（U-Boot 已显示 logo 就无所谓；
  想在 kernel 阶段也显示 logo 需配回 logo-memory-region 并把 logo 打进 resource）。

### 4.4 GPS（未实测；截至 2026-12-19 仍未实测，见 0.7）
- `/dev/ttyS3` 存在，`android.hardware.gnss@1.0-service` 运行，`getagpsdata` 运行；
  `dumpsys location`：`enabled=true`、`gps provider` 存在、`last location=null`（室内无定位属正常）。
- `ro.factory.hasGPS=0`；需室外实测定位，`logcat -b all | grep -i gnss` 看 HAL 是否收到 NMEA。

### 4.5 USB 网卡/蓝牙（未实测，需要插硬件；截至 2026-12-19 仍未实测，见 0.7）
- `/vendor/lib/modules/` 有 `8723cs/8822cs/8822es/8852be/aic8800_*/rtkm/bcmdhd/mali_kbase`，均在 `modules.load`；
- 当前 `lsmod` 仅 `bcmdhd`（板载 WiFi/BT，BT rfkill 初始化日志正常：uart_rts=83, reset=9, wake=90, wake_host=4）。
- 需插 USB 网卡 / 蓝牙设备后看 `lsmod`、`dmesg` 验证。

### 4.6 震动 HAL（v60 已启用，见 3.5；HAL 已验证可触发，实际震感待用户确认，见 0.4）
- 已加 `android.hardware.vibrator-service.rockchip`；`cmd vibrator_manager synced oneshot 800` 能驱动 HAL。实际震感待用户确认。

### 4.7 充电/电量（2026-12-16 早上的现象与结论；后续更新：USB 限流 850mA、电池校准、卡 81% 已修复，见 8.4/8.5/8.18 与 0.3）
- 现象：插 PC USB 一晚后开机即“低电关机”。串口日志：`rk818-bat: USB_CHARGER`；`healthd: battery l=0 v=3622 c=-438000`；
  `[38.5] rk818-charger: low power....soc=0, current=-763` → 关机。
- 原因：
  - 电池 3.62-3.68V。DT `ocv_table` 第一点 3400mV=0%、第二点 3675mV=5% → 3.66V 时 `dsoc`≈0~5% → 确实快没电了，低电关机是正常保护。
    `rsoc=62%`（remain_cap 4892/fcc 7916）是电量计剩余容量偏大/未校准，显示 SOC 用的是 `dsoc`(OCV)。
  - RK818 判定为 `USB_CHARGER`(SDP) 时输入限流 **450mA**（`rk818_charger.c` `INPUT_CUR450MA`，和原厂 4.4 一样）。
    开机亮屏整机 500-800mA → 净放电；只有息屏休眠时才能慢慢充（所以插 PC USB 一晚只充回去一点点，一开机又耗光）。
    PC 休眠/挂起 USB 口断电则完全充不进。
  - 墙充（DC/AC 检测为 `DC_CHARGER`/`USB_TYPE_AC_CHARGER`）用 `chrg_input`（DT `max_input_current=3000`）大电流充。
  - U-Boot 充电模式：PC USB 时日志 `rk818-bat: USB_CHARGER` 之后 `Not charging, online=0. Shutdown...`
    （`fg_rk818.c` `rk818_bat_get_charger_type()` 读 `VB_MON_REG & PLUG_IN_STS` 为 0）；DC 充电器时正常进充电循环（`DC_CHARGER` → 熄屏 → Wfi）。
- 结论/建议：不是软件把充电关了。先用 **5V/2A 墙充**充到 >20% 再做功能测试；`dumpsys battery`/`/sys/class/power_supply/battery/capacity` 看是否在涨。
  想让 PC USB 也能边用边充，可把 `USB_TYPE_USB_CHARGER` 的 `INPUT_CUR450MA` 改成 `INPUT_CUR850MA`（未改，保持原厂行为）。

### 4.8 开机 U-Boot logo 白线（未完全修复；boot_fix3 起加 `pwm_bl.quiescent=1` 缓解，最终效果待肉眼确认，见 0.4/0.7；详见 `白线问题记录.md`）
- 现象：开机 U-Boot logo 阶段闪一条横向细白线（左右贯穿，每次一条，位置随机上/下），进入安卓后无。
- 结论（多轮排查后）：
  - **白线在 U-Boot 的双通道 DSI（8-lane）首帧阶段**，与内核无关。试过 0x29 时机、black-first、背光时序、
    内核 handover（补 DSI loader_protect + logo-memory-region）都无效；handover 那版还会导致安卓黑屏（已回滚）。
  - 老系统（安卓7）显示 DTS 与现在完全一致（0xA03/8lane/同 init 序列/246MHz/1536x2048），区别是**老系统用安卓7 那套 U-Boot**，
    双通道 DSI 初始化方式不同；老 U-Boot 源码没有。
  - 疑似：master/slave 两个 DSI 使能顺序/首帧同步，或 DPHY 时钟首帧不稳；同源的偶发“左半花屏右半黑屏”也是双通道 DSI 初始化不稳定。
- 待修方向：对比安卓7 老 U-Boot 的 `dw_mipi_dsi` 双通道初始化；或调 `dw_mipi_dsi_enable`（master/slave 使能顺序+延时）。
- **注意**：这轮为修白线加的所有 U-Boot/内核显示改动都已回滚（0x29-after-video 保留、charge% 保留）。详细过程见 `白线问题记录.md`。

### 4.9 摄像头（**旧状态，已由第 8 节解决**：后摄/前摄预览、拍照、切换见 8.1/8.2/8.8/8.11；残留仅闪光灯物理 LED，见 0.5；原始排查见 `摄像头排查记录.md`）
- 现象：打开相机报 "Can't connect to the camera"；后摄 imx258、前摄 gc2375h 都识别但不出图。
- 断点：**ISP 的 MIPI 接收器（CIF_MIPI）一个帧都收不到**（无 FRAME_END、无错误），连 sensor 测试图案（彩条）也收不到；
  而 DPHY RX0 配置正确（ENABLE=0xf）、sensor 已识别/上电/24MHz 时钟/出流(0x0100=0x01)/4-lane(0x0114=0x03)。
- 结论：断在「sensor MIPI TX 实际输出 / DPHY RX 物理接收」这一层；疑似这颗 imx258 模块（挂 0x10 非常规地址、模块名 GEIR180089）
  寄存器初始化与标准 imx258 不完全一致，或 MIPI 时钟极性/线序不匹配。
- 调试方法（已验证）：给 `rkisp1.c` 的 `rkisp1_mipi_isr/config_mipi` 加 `pr_info` 打印 `CIF_MIPI_STATUS/RIS/CTRL`；
  `phy-rockchip-mipi-rx.c` 的 `mipidphy_rx_stream_on` 用 `read_grf_reg` 打印 GRF；`v4l2-ctl -d /dev/v4l-subdev3 --set-ctrl test_pattern=1` 吐彩条。
- 下一步：对着这颗 sensor 的 datasheet 逐个寄存器比对 imx258 初始化；或参考原厂 4.4 `/etc/cam_board.xml` 的 sensor 时序。
- 注意：这轮加的摄像头调试日志已全部撤掉（内核已干净）。

---

## 5. 关键文件位置（服务器上 `/home/steven/rk-board-dev/android13/rk-android13/`）

- DTS：
  - `kernel-5.10/arch/arm64/boot/dts/rockchip/rk3399/1r1b-m10.dts`（主；vopb assigned-clocks、charge-animation、logo-memory-region 删除）
  - `kernel-5.10/arch/arm64/boot/dts/rockchip/rk3399/1r1b-m10-board.dtsi`（板级/面板/dsi/vopb/触摸/笔/马达/rt5651 —— 新增 rt5651 的 `clocks`/`clock-names`/`pinctrl-0 = <&rt5651_hp_det &i2s_8ch_mclk>`）
- 驱动 / 模块：
  - `kernel-5.10/drivers/input/touchscreen/wacom_i2c.c`（**已重写：轮询 + INPUT_PROP_DIRECT**；旧版备份 `/home/steven/wacom_i2c.c.bak`）
  - `kernel-5.10/drivers/input/touchscreen/focaltech_touch/focaltech_core.c`（触摸）
  - `kernel-5.10/sound/soc/codecs/rt5651.c`（加了 `LOUT DIFF Switch`）
  - `kernel-5.10/drivers/gpu/drm/panel/panel-simple.c`（avdden/aveeen GPIO 补丁）
  - `kernel-5.10/drivers/usb/dwc3/core.c`（**v-final：autosuspend delay 100→-1，修 USB 掉线**）
  - `kernel-5.10/drivers/media/platform/rockchip/isp1/rkisp1.c`、`drivers/media/i2c/imx258.c`、`gc2375h.c`、
    `drivers/phy/rockchip/phy-rockchip-mipi-rx.c`（摄像头，**目前仍坏**，调试日志已撤）
- Android：
  - `hardware/rockchip/audio/tinyalsa_hal/audio_hw.c`（**start_output_stream：无 HDMI 声卡时跳过 HDMI 分支**）
  - `hardware/rockchip/audio/tinyalsa_hal/codec_config/rt5651_config.h`（speaker_normal 增加 LOUT 通路控制）
  - `hardware/rockchip/power_aidl/Power.cpp`（**ClusterInfo::_minFreq 下限：GPU 800MHz / CPU policy4 1008000**）
  - `device/rockchip/rk3399/init.rk3399.rc`（boot_completed：GPU min_freq=800000000；A72 policy4 min_freq=1008000）
  - `device/rockchip/rk3399/rk3399_t/overlay/frameworks/base/core/res/res/values/config.xml`（**config_longPressOnPowerBehavior=1**）
  - `device/rockchip/rk3399/rk3399_t/rk3399_t.mk`（`ro.surface_flinger.primary_display_orientation=ORIENTATION_0`；
    **`PRODUCT_PACKAGES += android.hardware.vibrator-service.rockchip`**）
  - 变体：`device/rockchip/rk3399/rp_boards/1r1b-m10-rk3399.mk`（`BoardConfig.mk` 是指向它的 symlink）
- U-Boot（v59 起）：
  - `u-boot/arch/arm/dts/rk3399-1r1b-m10.dts`（追加了 panel/backlight/dsi1/aliases/vopb/route-dsi；旧版备份 `/home/steven/uboot-1r1b-m10.dts.bak`）
  - `u-boot/drivers/video/drm/rockchip_panel.c`（新增 avdden/aveeen GPIO；旧版备份 `/home/steven/uboot-rockchip_panel.c.bak`）
  - `u-boot/drivers/power/charge_animation.c`（`if (0 && pdata->android_charge)` 保留；**v-final：image[] 改 101 项 1% 档 + 静态显示当前 SOC**）
  - `u-boot/tools/images/battery_0.bmp`..`battery_100.bmp` + `battery_fail.bmp`（1% 档电池图，生成脚本 `D:\temp\e人e本\gen_battery.py`）
  - 构建脚本：`/home/steven/build_uboot.sh`（`./build.sh -U`）；resource 重打脚本 `/home/steven/rebuild_resource.sh`
- 调试工具（服务器 `/home/steven/`）：
  - `wtool.c` / `wtool`（静态 aarch64，用 `aarch64-linux-gnu-gcc -static` 编译）：读/写 i2c-3 0x09，`query|read|throw|write|poll|pin`
  - `build_v55.sh`（内核+DTB+boot/recovery+update）、`build_v57.sh`（Android -A + update）
- 本机参考资料：`D:\temp\e人e本\adapt\orig_tablet.dts`（原厂 4.4 DTB dump，权威）、
  `D:\temp\e人e本\Eben-M10-Mainline-Linux-main\`（主线移植仓库，含 `kernel/rk3399-m10-full.dts`、`panel-eben-m10.c`、`m10-vop-data-swap.patch`、`wacom-i2c-m10.patch`、`rt5651-lout-diff.patch`）
- 本机新文档（2026-12-17）：`D:\temp\e人e本\白线问题记录.md`（开机白线完整排查+待修方向）、
  `D:\temp\e人e本\摄像头排查记录.md`（摄像头断点定位+调试方法+待修方向）——**接手先读这两份**。
- 原厂 4.4 内核源码（服务器）：`/home/steven/rk-board-dev/android8.1/android-8.1-source/kernel/`

## 6. 最近固件（历史记录；最新交付固件以 0.1 / 8.18 为准）

- **最终版（2026-12-17 08:05）**：`/home/steven/update_final_1r1b-m10.img`，MD5 `3f9cbd738c8409c5cd5163fff59722f1`，1,894,123,992 字节
  （`rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261217-080528.img`）
  - boot.img md5 `729c2d19`、uboot.img md5 `86350ec1`。
  - 内核 #118+（干净，无调试日志）：dwc3 自动休眠禁用（USB 掉线修复）。
  - DTB：`/delete-property/ logo-memory-region;`（交接仍禁用）、录音路由、rt5651 MCLK 等 v60/v67 的 DTB 内容。
  - U-Boot：0x29-after-video（panel display-on-after-video）+ 1% 档充电百分比图标。
  - resource.img 含 101 张 battery_*.bmp（1% 档）+ logo。
- **v84（boot）/ v76（uboot）**：即上面的最终版组成；boot_v84.img 本地在 `D:\temp\e人e本\boot_v84.img`（未单独存，update_final 即此组合）。
- **v67（2026-12-16 10:12）**：`update-1r1b-m10-android13-lcd-20261216-101225.img`，MD5 `a8062a0a6250abd44ebea857b2004a7f`
  - 移除 `/delete-property/ logo-memory-region` 前的显示修复（显示恢复正常）；U-Boot logo 显示修复。
- **v61（2026-12-16 07:41）**：`update-1r1b-m10-android13-lcd-20261216-074111.img`，MD5 `2508c7055d8ca872a4f9f0d72dcb52a1`，1,888,481,752 字节
  - 在 v60 基础上只改了 U-Boot（uboot.img md5 `fb4f5d30c24618c89736b15d15644c74`）：修复 U-Boot 显示
    （rockchip_crtc `clk_set_defaults` 非致命、dual-channel-swap 布尔写法、dsi `rockchip,dual-channel` 双通道识别），
    目标：logo.bmp / 充电动画能显示。其余分区同 v60。
  - 只更新 uboot 分区即可测试：Android 里 `adb root; adb push uboot.img /data/local/tmp/; adb shell "dd if=/data/local/tmp/uboot.img of=/dev/block/by-name/uboot bs=4096; sync"; adb reboot`
    （本目录也有 `uboot_v61_display_fix.img`）。
- **v60（2026-12-16 01:31）**：`update-1r1b-m10-android13-lcd-20261216-013117.img`，MD5 `b15d1404f21af3703da249e7a1d32833`，1,888,481,752 字节
  - 内核 #112（2026-12-15 23:20:51）：wacom 轮询 + INPUT_PROP_DIRECT
  - DTB：rt5651 MCLK（clocks + i2s_8ch_mclk pinctrl）+ 录音路由（micbias1/IN1P/IN2P/IN3P）
  - U-Boot（v59）：VOPB + 双通道 MIPI DSI + panel + backlight + route-dsi（logo/充电动画）
  - recovery.img 已重打
  - system/vendor：音频 HAL（跳过 HDMI 分支）、rt5651 HAL 路由、power menu RRO overlay、
    power HAL 频率下限（GPU 800MHz / A72 1008MHz）、init.rk3399.rc GPU min 800MHz、vibrator AIDL HAL
  - 已验证：笔正常不闪、外放有声、长按电源菜单、vibrator HAL 被系统识别并可触发、新 U-Boot 正常启动且内核接管无花屏
  - 待用户确认：U-Boot logo / 充电动画 / 关机充电的显示效果、实际震感、录音效果
- v59 `update-...-20261216-010919.img`：v58 + 新 U-Boot（无 vibrator HAL）
- v58 `update-...-20261216-003337.img`：v57 + 录音路由 DTB + 性能下限（power HAL + rc）
- v57 `update-...-20261215-234302.img`，MD5 `d21651ec33fb27453e2080e35c6fb7a8`：内核 #112 + MCLK DTB + 音频 HAL + power menu RRO
- v56 `update-...-20261215-233224.img`：仅内核+DTB（笔轮询 + MCLK），无 Android 部分
- v55 `update-...-20261215-232223.img`：仅笔轮询内核
- v54 `update-...-20261215-222531.img`，MD5 `b26bc2252521ee8e47c8afab1c3df9e8`（交接时的版本）
- v53 `...210022.img`（震动极性错导致一直震，作废）、v50 `...175033.img`（笔禁用不闪版）

## 7. 经验与坑
- 每次改完 DTB 必须用 dtc 反编译确认属性真的进去了；内核改动必须确认 `/proc/version` 变了。
- `./build.sh -u` 只重打 update.img，不重编内核/recovery/Android。
- Android 13 的 PRODUCT_PACKAGE_OVERLAYS 是 RRO（`/product/overlay/*.apk`），改 framework 资源不要只推 framework-res.apk。
- 设备音频 HAL 是 32 位（`/vendor/lib/hw/`），不是 lib64。
- `adb remount` 的 overlayfs 重启后变只读，每次重启要重新 remount 才能 push /system /vendor /product。
- 电磁笔 IRQ 线在本机不可用（恒高），只能轮询；THROW 命令(05 00)是进入上报模式的开关。
- rt5651 的 DAPM 链：AIF1RX → IF1 DAC → IF1 DAC1 L/R → DAC MIXL/R(INF1) → Audio DSP → Stereo DAC MIXL/R(DAC L1/R1) → DAC L1/R1 → 输出；
  少开一个 DAPM 开关（如 `Stereo DAC MIXL DAC L1 Switch`）整条链就不上电，寄存器 `0x63` 的 HM/LOUT 位就不会置位。
- 视觉/听觉类问题必须让用户确认（无法通过 adb 看屏/听声）；但 `screencap` 可以抓图自查部分 UI（如电源菜单）。
- 电源键长按模拟：`sendevent /dev/input/eventN 1 116 1; sendevent ... 0 0 0`（必须带 SYN_REPORT），gpio-keys 是 event5。
- 改完 `init.rk3399.rc` / rc 文件需要重启才生效；改 Android 后快速验证：`adb remount` + push 单文件 + restorecon（overlayfs，重启后失效）。
- `PRODUCT_PACKAGE_OVERLAYS` → RRO（`/product/overlay/*.apk`）；`PRODUCT_PACKAGES` 新增的模块在 `./build.sh -A` 后进 super.img，单独验证要 push 二进制及其依赖 .so（如 `android.hardware.vibrator-V1-ndk.so` → `/vendor/lib64/`）。
- Rockchip power HAL 会覆盖 CPU/GPU min_freq：想持久化下限要改 `hardware/rockchip/power_aidl/Power.cpp` 的 `_minFreq`，而不是只在 init 里写一次。
- U-Boot 显示：`display-subsystem/route/<route-dsi>` 的 `connect` 指向 VOP 端点的 endpoint（`&vopb_out_mipi`）；U-Boot 的 `rockchip,dual-channel-swap` 要写 `= <1>`；
  slave DSI 节点名必须 `dsi@ff968000`；调试 U-Boot 前先备份 `uboot` 分区（可在 Android 里 `dd if=/dev/block/by-name/uboot` 读出），
  U-Boot 起不来时用 RKDevTool Maskrom（音量+ 插 USB）刷回或整包刷机。
- 别在 USB 连着的时候让平板关机（`poweroff`/`reboot -p`）：`uboot-charge-on=1` 会进 U-Boot 充电动画循环，拔 USB 会直接关机，没 adb 可用了；长按电源可退出充电进系统。
  关机状态下插 USB 会进充电动画；RKDevTool 刷机需关机 + 按住音量+ 插 USB 进 Maskrom/Loader。
- **改 DTB 后必须重打 resource.img**：`resource.img`（boot.img 的 second 段）里内嵌 `rk-kernel.dtb`，是 U-Boot 传给内核的 DTB；
  只跑 `make bootimage` 不会更新它。流程：`scripts/resource_tool <dtb> logo.bmp logo_kernel.bmp` → `u-boot/scripts/pack_resource.sh ../kernel-5.10/resource.img` → `cp u-boot/resource.img kernel-5.10/resource.img`。
- **`make bootimage` 会缓存**：改完 resource.img 后要 `rm -f out/target/product/rk3399_t/boot.img` 强制重打，否则 ninja 不重新打包（md5 不变）。
- **adb 掉线先看 USB 自动休眠**（`/sys/class/udc/fe800000.usb/device/power/autosuspend_delay_ms`），息屏掉线多半是 dwc3 100ms 自动休眠，别当设备死机。
- 串口控制台（COM19 115200）在 adb 掉线时是**救命通道**：设备活着但 adb 断时，串口有 `console:/ $` shell，可 `setprop sys.usb.config none; setprop sys.usb.config adb` 强制 USB 重新枚举恢复 adb。


## 8. 2026-12-17 摄像头修复完成（boot_camfix7.img / 内核 #132）

- 后摄 IMX258 预览已正常工作（screencap 验证画面正常、AF ACTIVE_FOCUSED、rkisp1 中断 ~30fps）。
- 关键修复：
  - imx258.c：__imx258_start_stream 先写 imx258_global_regs；set_fmt 的 link_freq 控制改传菜单索引 0/1；
    2096x1560 模式改为 642Mbps（link 321MHz：0x0307=0x6b、0x0820/21=0x0a08），
    VTS=0x0638、exp_def=0x062E、pixel_rate=256800000（30fps）；原先 798Mbps 在整机 DPHY 下无 MIPI 活动。
  - gc2375h.c：__gc2375h_start_stream 开头补写 gc2375h_global_regs。
  - phy-rockchip-mipi-rx.c：保留 runtime PM 使能 + RK3399 RX0 序列补丁（已清理临时调试打印）。
  - 
k3399-1r1b-m10-camera.dtsi：cc_cam 的 enable-gpios 改为 fixed-regulator 识别的 gpio；
    imx258 
eset-gpios 改 GPIO_ACTIVE_HIGH；gc2375h 
eset-gpios 保持 GPIO_ACTIVE_HIGH。
- boot 镜像：oot_camfix7.img，md5 d24ab513976c1798357fbc4012383528（已刷入设备）。
- 仍待用户肉眼确认：第一屏 U-Boot logo 结束时是否还有斜纹（boot_fix3 起已加 pwm_bl.quiescent=1）。

---

## 8. 2026-12-18 修复批次（照片/前摄/闪光灯/电池校准/USB 充电/通知无声）

> **（历史版 d670）完整固件（服务器）**：`/home/steven/update_final_1r1b-m10.img`
> MD5 `d670efca2a7595c9538198f792d58509`，大小 1,900,020,184 字节
> 对应 `rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261218-010539.img`
> boot.img MD5 `a2717b2c9384d758a76deea4af4c955c`，内核 Image MD5 `4f45d544559109e73dfbfd7e54a8486a`（#134），
> resource.img MD5 `e2922a8b2865d9cbffaa955a71aaea4c`。uboot 未改（仍是 86350ec1）。

### 8.1 相机拍照没反应（已真机验证）
- 根因：`hardware/rockchip/camera_engine_rkisp`（librkisp.so，实际用的 3A 引擎）进入 AE PRECAPTURE 后
  `aeResults.converged` 永远为 0（该版本无可用闪光灯 precap 算法，且 processResult 没有 60 帧兜底），
  相机 App 永远卡在 `ConvergedImageCaptureCommand.waitForAEConvergence`；HAL 收不到 JPEG 请求。
- 修复：
  1. `hardware/rockchip/camera_engine_rkisp/interface/settings_processor.cpp`：忽略 AE precapture trigger（START→IDLE），保持 AE 正常收敛；
  2. `hardware/rockchip/camera_engine_rkisp/modules/isp/rkiq_handler.cpp`：`RKCAMERA3_PRIVATEDATA_STILLCAP_SYNC_NEEDED` 恒报 0，避免 HAL 等 ISP flash stillcap 同步；
  3. `hardware/rockchip/camera/psl/rkisp1/ControlUnit.cpp`：RAW+3A 路径也创建 `SocCamFlashCtrUnit` 并在 processRequestForCapture 中调用 `setFlashSettings()`，由 V4L2 flash 子设备驱动闪光灯。
- 验证：后摄拍照成功保存 `/storage/emulated/0/Pictures/IMG_*.jpg`，waitAF 0.3s、waitAE 0.35s、captureBurst 后约 1.5s 出图。

### 8.2 前摄切换（已真机验证）
- 根因：`camera3_profiles_rk3399.xml` 中 cameraId=1 gc2375h 的 `<lens.facing value="BACK"/>` 写错，App 认为无前摄隐藏切换按钮。
- 修复：改为 `FRONT`。验证：点“选项”出现 camera_toggle_button（后置/前置），切换后 cameraId=1（GC2375H）打开、出预览并拍照成功（1600x1200 JPEG）。

### 8.3 闪光灯 / 手电（驱动与 HAL 链路已验证，物理 LED 待用户确认）
- 新增内核驱动 `drivers/media/i2c/rk_gpio_flash.c`（Kconfig `VIDEO_RK_GPIO_FLASH`，已加入 .config 和 rockchip_defconfig）：
  V4L2 flash 子设备 `m00_b_gpio-flash_led0`（/dev/v4l-subdev4），GPIO 用 FlashEn=gpio3 4、FlashTrigger=gpio3 9（active high）；
  支持 LED_MODE/TORCH/FLASH/STROBE/TIMEOUT 等控制。
- DTS：`rk3399-1r1b-m10-camera.dtsi` 增加 gpio_flash 节点 + pinctrl，imx258 增加 `flash-leds = <&gpio_flash_led0>`。
- 验证：media-ctl entity Flash；v4l2flash query/torch/off/flash/strobe 均成功，debugfs gpio 100/105 随模式 hi/lo；
  拍照时 HAL 日志出现 `set fl V4L2_CID_FLASH_LED_MODE to 2, success`（TORCH）。
- 注意：强制 torch 期间后摄预览 AE 曝光时间/增益未变化、电池电流也未见明显 LED 负载，怀疑该机实际无闪光灯 LED 或引脚/极性不是这两根；需用户在真机看镜头旁 LED 是否亮，若不亮可能需取消 profile 的 flash.info.available 或改引脚极性。

### 8.4 电池校准 / 断电池重接 0%（逻辑+手动校准已验证）
- `rk818_battery.c`：
  1. 新增 `rk818_bat_get_calib_voltage()`：BAT_OCV 读数无效（如重接后读到 1977mV）或与实测电压偏差>250mV 时改用实测电压/relax 电压算 SOC；
  2. `rk818_bat_first_pwron` / not_first_pwron 各 OCV 分支改用该函数；
  3. 新增手动校准：`echo o > /sys/devices/platform/ff3c0000.i2c/i2c-0/0-001c/rk818-battery/bat`（且 dsoc<=0 但电压>=3500mV 时自动从电压重算，避免重接后一直 0%）。
- 验证：`echo o` 后 capacity 从 10 → 38（实测 3.795V），dmesg `force calib: vol=3789 dsoc=38 ...`。
- 注意：在设备最后一次 reboot 后电池电量曾显示 0（之前写入的 FG_RESET_NOW 模拟重接未走到 first_pwron），自动从 0% 兜底逻辑是之后（#134）才加入的，需最终固件上复测断电池重接。

### 8.5 USB 睡眠不充电
- `rk818_charger.c`：USB SDP（USB_TYPE_USB_CHARGER）限流从 `INPUT_CUR450MA` 改为 `INPUT_CUR850MA`。
- 验证：kernel log `ac=0 usb=1 ... input=850`，充电时电池电流转为正（+138mA～+207mA），电压上升（3.6→3.8V）。PC 端口若只给 500mA 仍可能充得慢，建议用 5V/2A 充电头复测睡眠充电。

### 8.6 插 USB 开机消息通知无声
- 排查：当前 boot 日志中 audio HAL 能正常 openOutput/adev_create_audio_patch/createAudioPatch（SPEAKER），未复现无声音；对 `audio_hw.c` 做了防御性修复并编入 32 位 `/vendor/lib/hw/audio.primary.rk30board.so`：
  1. `start_output_stream()` 若 `out->num_configs==0`（未收到 createAudioPatch）则用 out->device 兜底并应用路由，否则整个 for 循环不执行导致完全无声；
  2. route_device 为 0 时兜底 SPEAKER；
  3. `adev_create_audio_patch` playback 分支 `if (in != NULL)` 改为 `if (out != NULL)` 修复重新 start_output_stream。
- 该修复已编入最终固件，但因设备随后掉线尚未在真机复测。

### 8.7 设备当前状态（重要）
- 2026-12-18 01:00 左右在设备上执行电池 `echo n`（FG_RESET_NOW）并重启测试后，设备在约几分钟后从 Windows/adb 消失（`adb devices` 为空，Windows 也无 Rockchip/ADB USB 设备），怀疑电池 0% 关机或 PC USB 口保护/掉线。
- 需要用户给设备重新上电/拔插数据线后再刷最终固件 `/home/steven/update_final_1r1b-m10.img` 并复测：拍照、前摄切换、闪光灯物理 LED、电池重接校准、USB 睡眠充电、插 USB 开机通知声音。



### 8.8 前摄过暗 + 旋转 90°（已真机验证）
- 用户反馈（在 d670... 固件上）：拍照、前后摄切换、开机通知声音、电量/充电均正常；剩余“前摄特别黑且画面旋转 90°”。
- 根因（日志定位）：`hardware/rockchip/camera/etc/camera/camera3_profiles_rk3399.xml` 的 gc2375h（cameraId=1）profile 仍写 `<sensorType value="SENSOR_TYPE_SOC"/>`。
  `ControlUnit::init()` 因此跳过 `RkCtrlLoop`（logcat：`ControlUnit: No need 3A control, isSocSensor: Yes`），
  前摄没有加载 ISP/3A，`vendor.cam.librkisp.iqfile.name` 一直保持后摄 imx258 的 IQ，曝光/增益固定（exposure=1000、gain=300），
  params stream on 超时；同时该 profile 的 `<sensor.orientation>` 为 90，导致画面旋转。
- 修复（`camera3_profiles_rk3399.xml` gc2375h profile）：
  1. `<sensorType>` 改为 `SENSOR_TYPE_RAW`；
  2. `<sensor.orientation>` 90 → `270`；
  3. `<Hal_tuning_RKISP1>` 补 `<supportTuningSize value="1600x1200"/>`（匹配 IQ 与 sensor 输出）。
- 真机验证（临时 bind-mount 新 profile 并重启 `vendor.camera-provider-2-4`；无重编）：
  - `getprop vendor.cam.librkisp.iqfile.name` = `/vendor/etc/camera/rkisp1/gc2375h_hs752af-s20-v02_tr213-h02.xml`；
  - 手动查询 `/dev/v4l-subdev2`：exposure=1117、analogue_gain=106（随 AE 动态变化），dmesg 无 `waiting on params stream on event timeout`；
  - front 预览截图正常亮度、方向正立；点击快门保存 `/sdcard/Pictures/IMG_20261217_173953.jpg`（1600x1200，灰度均值 125，文字/纸箱正立）。
- 注意：设备端验证只是临时 bind-mount（重启失效；测试时 `/vendor` 内的旧 camera3_profiles.xml 被截为 0 字节），必须刷入下方新完整固件，不能只重启。

### 8.9 下拉快捷设置无手电筒开关
- 根因：系统未声明 `android.hardware.camera.flash`。设备 `/vendor/etc/permissions/` 只有 camera/camera.front/external，
  `pm list features | grep flash` 为空；SystemUI `FlashlightControllerImpl` 依赖 `FEATURE_CAMERA_FLASH`，所以 QS flashlight tile 被判定不可用并移除。
- 修复：`device/rockchip/rk3399/device.mk` 的 `BOARD_CAMERA_SUPPORT` 块增加
  `frameworks/native/data/etc/android.hardware.camera.flash-autofocus.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.camera.flash-autofocus.xml`
  （该 XML 含 camera.any/camera/autofocus/flash 特性；后摄静态元数据 `flash.info.available=TRUE`，RAW 路径已创建 `SocCamFlashCtrUnit` 并驱动 V4L2 flash 子设备）。
- 构建验证：`out/target/product/rk3399_t/vendor/etc/permissions/android.hardware.camera.flash-autofocus.xml` 存在（1052 字节）；
  `super.img`/更新包内已含 `android.hardware.camera.flash`。刷机后验证 `pm list features | grep -E 'camera.*flash'` 及下拉快捷设置手电筒开关；物理 LED 是否亮仍请用户确认。
- 顺带清理：把源码树中未跟踪的旧备份 `hardware/rockchip/camera/etc/camera/camera3_profiles_rk3399.xml.bak_fix8` 移出到 `/home/steven/camera3_profiles_rk3399.xml.bak_fix8`，避免占用本就很满的 vendor 分区（out 中副本也删除）。

### 8.10 最新最终完整固件
- 服务器：`/home/steven/update_final_1r1b-m10.img`
- 源文件：`rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261218-091640.img`
- 大小：1,899,901,400 字节；MD5：`a6297404fdff5f997dd9e16efd0c8d07`
- 组成：boot.img MD5 `c9db1d43dbb2f69bb06fbcbbe827c6dd`（内嵌 kernel Image MD5 `4f45d544559109e73dfbfd7e54a8486a`，kernel #134；cmdline 含 `pwm_bl.quiescent=1`）；
  resource.img MD5 `e2922a8b2865d9cbffaa955a71aaea4c`；uboot.img MD5 `39d3ea7c13c09fda54b4f99f4d02f950`（未改）。
- 本轮源码改动确认已进 out：`out/.../vendor/etc/camera/camera3_profiles.xml` 与源码 MD5 一致 `0d80e2490c41e7598984bd053d121314`（gc2375h：RAW / 270 / 1600x1200）；
  vendor 权限目录含 `android.hardware.camera.flash-autofocus.xml`。
- 刷入后请用户确认：前摄画面亮度与方向、前后摄拍照/切换、下拉快捷设置手电筒开关（及物理 LED 是否亮）、电池断接自动校准、USB 睡眠充电、开机通知声。


### 8.11 刷入 a629... 最终固件后的功能验收（2026-12-18 上午）
- 设备启动正常：`ro.build.date` 为 `Fri Dec 18 09:14:01 CST 2026`，内核 `5.10.157+ #134`；`/vendor/etc/camera/camera3_profiles.xml` 121138 字节、MD5 `0d80e2490c41e7598984bd053d121314`，`/vendor/etc/permissions/android.hardware.camera.flash-autofocus.xml` 1052 字节存在，无 bind-mount 残留；`pm list features` 含 `android.hardware.camera.flash`。
- 后摄：Camera2 预览正常（IQ `/vendor/etc/camera/rkisp1/imx258_GEIR180089_LG500627G.xml`），拍照成功 `/sdcard/Pictures/IMG_20261218_012636.jpg`（4096x3072，727197 字节，灰度均值 88.1）。
- 前摄：three-dots 菜单 `camera_toggle_button` 切换成功，IQ 切到 `/vendor/etc/camera/rkisp1/gc2375h_hs752af-s20-v02_tr213-h02.xml`；预览亮度正常，拍照成功 `/sdcard/Pictures/IMG_20261218_012850.jpg`（1600x1200，97131 字节，灰度均值 121.7），方向正立（与 8.8 已验证画面一致），dmesg 无 params stream timeout。
- 手电筒：`sysui_qs_tiles` 默认含 flashlight；点击 QS 手电筒 tile 状态 Off→On，logcat `CameraService: Torch for camera id 0 turned on for client PID 839`，debugfs `gpio-100 flash-en out hi`、`gpio-105 flash-trigger out hi`；再点 On→Off，torch off，GPIO 回 lo。物理 LED 是否实际亮需用户肉眼确认（硬件通路由 GPIO 高电平已确认）。
- 电池/充电：`dumpsys battery` level=53%，status=2（Charging），USB powered=true，AC powered=false，voltage≈3794mV；`/sys/class/power_supply/*/status` 为 Charging。
- 音频：logcat 可见 `modules.primary.audio_hal: start_output_stream: i = 0, device = 0x2`（SPEAKER）路径正常。
- 刷机后数据被重置（/data 首次启动于 01:14，初始 locale=en-US、timezone=GMT、rotation=0）。测试时临时将旋转设为 1（横屏 2048x1416）完成后已恢复为 0。

### 8.12 默认语言改为简体中文、默认时区改为中国并重编完整固件
- 需求：Android 默认语言中文，默认时区中国，需在源码/固件长期生效；不得影响 `cm01-rk3399`。
- 修改仅落在 `device/rockchip/rk3399/rk3399_t/rk3399_t.mk`（rk3399_t 产品，`cm01-rk3399` 不受影响）：
  - `PRODUCT_LOCALES := zh_CN en_US`：`build/make/core/sysprop.mk` 取首项生成 `ro.product.locale=zh-CN`；AndroidRuntime/SystemServer 在 `persist.sys.locale` 为空时由 `ro.product.locale` 初始化默认 Locale；`out/.../system/build.prop` 已确认 `ro.product.locale=zh-CN`（原为 en-US）。
  - `PRODUCT_PROPERTY_OVERRIDES += persist.sys.locale=zh-CN persist.sys.timezone=Asia/Shanghai`：本板 `BOARD_PROPERTY_OVERRIDES_SPLIT_ENABLED=true`，两项写入 `out/.../vendor/build.prop`（166–167 行）；首次开机 `/data/property` 无持久化覆盖时，init 加载这两个默认值，SystemServer 校验 `persist.sys.timezone` 合法（Asia/Shanghai）后不会回退 GMT；用户后续在设置里改语言/时区会写入 `/data/property` 持久化并覆盖默认值。
- 构建结果：`bash /home/steven/final_build.sh` 成功（`./build.sh -A` + `-u`），新完整固件：
  - `/home/steven/update_final_1r1b-m10.img`
  - 源文件 `rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261218-115524.img`
  - 大小 `1,766,035,928` 字节；MD5 `a6aaa71c62cb6288538fc4f6b27c39c7`
  - `super.img` MD5 `00fe20c4b1d8316f049e08232b2e7b32`（1,661,371,312 字节）；`boot.img` MD5 `2b44d2377de326946a2d4213f1cafeb2`；`resource.img` MD5 `e2922a8b2865d9cbffaa955a71aaea4c`；`uboot.img` MD5 `39d3ea7c13c09fda54b4f99f4d02f950`；内核 Image MD5 `4f45d544559109e73dfbfd7e54a8486a`（#134），cmdline 仍含 `pwm_bl.quiescent=1`。
  - 已校验 `super.img` 字节流包含 `ro.product.locale=zh-CN`、`persist.sys.locale=zh-CN`、`persist.sys.timezone=Asia/Shanghai`，不再包含 `ro.product.locale=en-US`；前摄 profile MD5 仍 `0d80e2490c41e7598984bd053d121314`，flash 权限 XML 仍在。
- 待用户刷入新固件（`a6aaa71c...`）整包后确认：首次开机界面为简体中文、时区为中国（Asia/Shanghai，非 GMT）；同时复验前摄亮度/方向、前后摄切换与拍照、手电筒开关及物理 LED、电池/充电、开机通知声。


### 8.13 闪光灯/手电 + USB 充电指示灯修复（2026-12-18 下午）
- 现象：8.10/8.11 固件里手电筒/闪光灯软件链路全通（HAL logcat、feature、QS tile、GPIO 拉高都正常），但物理 LED 不亮；USB 口附近无充电状态灯。
- 排查方式：用户换接了另一台原厂 Android 7.1.2 设备（adb serial `M10105HHZA000063`，fingerprint `Android/rk3399_mid/rk3399_mid:7.1.2/NHG47K/wlq01301932`，build 2021-01-30），直接在这台原厂机上核对硬件定义。

#### 充电指示灯（已确认，改动正确）
- 原厂机正在充电时：`/sys/class/leds/led_r/brightness=255`、`led_g/led_b=0`，即红色常亮；`/sys/kernel/debug/gpio` 里 `gpio2` 的 pin2（GPIO2_A2）`out hi`。
- 结论：充电/通知指示灯 = 原厂 4.4 DTB 的 `gpio-leds`（`led_r/led_g/led_b` = GPIO2_A2/A3/A4，均高有效，R/G 带 retain-state-suspended）。
- 原厂 `lights.rk3399.so` 写 `/sys/class/leds/led_{r,g,b}/brightness`；Android 13 的 AIDL HAL（`hardware/rockchip/light_aidl`）读写的是**同一套路径**，只是之前 5.10 DTS 缺 `gpio-leds` 节点 → 无 sysfs 节点 → HAL 只上报了背光。
- 注意：原厂内核的 `led_r` 也没有 `blink` 文件（`blink` 属性在原厂 4.4 上同样不存在，HAL 的 blink 分支本来就是静默失败）；所以充电灯走 brightness 常亮即可，不需要 blink。
- 修改：`kernel-5.10/arch/arm64/boot/dts/rockchip/rk3399/1r1b-m10-board.dtsi` 末尾新增 `gpio-leds` 节点 + `leds` pinctrl（led_r/g/b = gpio2 A2/A3/A4，R/G retain-state-suspended）。

#### 闪光灯/手电（根因 + 修改）
- 根因：原 5.10 摄像头 DTS 里 `gpio-flash` 用的 `flash-en=gpio3 A4`、`flash-trigger=gpio3 B1` 来自 `cam_board.xml` 的 `FlashEn/FlashTrigger`，但原厂机上这两个引脚（gpio3 pin4=1100、pin9=1105）**没有被任何驱动占用**（`/sys/kernel/debug/gpio` 无记录），是 CameraHal v1(rk_camsys) 的残留字段，本机 imx258 走的是 CameraHal v2(ISP/rk-isp10) 路径，根本不驱动它们。
- 正确引脚（来自原厂 4.4 DTB 的 ISP pinctrl）：闪光灯由 ISP 硬件闪光输出驱动——
  - `isp-flash-trigger` = GPIO1_A3（pin3，主闪 strobe，active high）
  - `isp-prelight`    = GPIO1_A4（pin4，补光/手电 torch，active high）
- 修改：`kernel-5.10/arch/arm64/boot/dts/rockchip/rk3399/rk3399-1r1b-m10-camera.dtsi`
  - `flash-en-gpios`: `gpio3 4` → `gpio1 4`（ISP prelight / 手电）
  - `flash-trigger-gpios`: `gpio3 9` → `gpio1 3`（ISP flash strobe）
  - pinctrl `flash_gpios` 同步改为 gpio1 RK_PA4/RK_PA3。
- 语义映射：rk_gpio_flash 驱动 torch 模式 = en+trig 同时高（GPIO1_A4+A3 都拉高→LED 亮）；flash 模式 = en 高、strobe 时 trig 拉高并按时长自动关。

#### 新固件
- `/home/steven/update_final_1r1b-m10.img`（源文件 `rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261218-123047.img`）
- 大小 `1,766,044,120` 字节；MD5 `d8fc191583d0eacd8738648164ecf1a2`
- `resource.img` MD5 `612769d72cdd873f10a94c97b256119b`（含新 DTB）；`boot.img` MD5 `be535c6f9b3a3b46a261796e9f70ad96`；`uboot.img` 不变 `39d3ea7c13c09fda54b4f99f4d02f950`；内核 Image 不变 `4f45d544559109e73dfbfd7e54a8486a`（#134）。
- 已用 dtc 反编译 `1r1b-m10.dtb` 核对：`gpio-leds`（led_r/g/b→gpio2 A2/A3/A4）、`gpio-flash`（flash-en=`<0x5c 0x04>`=gpio1 A4、flash-trigger=`<0x5c 0x03>`=gpio1 A3）均已写入。
- 系统/vendor 分区与 8.12 固件一致（本轮仅 DTS 变化），语言仍为 zh_CN、时区 Asia/Shanghai。

#### 待用户刷入新固件（d8fc1915...）确认
- 充电时 USB 口附近应亮红灯（充满转绿）；下拉通知/低电量时也可能用 RGB。
- 相机手电筒开关（QS flashlight）应点亮后摄闪光灯；后摄拍照开闪光应亮。
- 若物理 LED 仍不亮，需用万用表量 GPIO1_A3/A4 电平（应为 3.3V 高）并排查闪光灯模组/串阻本身。

#### 设备序列号注意
- 本机调试设备 adb serial 历史上是 `2f57e3e5f9d2e06`（CPU ID）；用户中途换接过原厂机 `M10105HHZA000063`。继续调试 Android 13 时请以实际 `adb devices` 为准，勿硬编码 serial。


### 8.14 充电指示灯灯号映射 bug + 最终固件（2026-12-18 下午）
- 8.13 补上 `gpio-leds` 后，`/sys/class/leds/led_{r,g,b}` 出现了、AIDL 灯光 HAL 也上报了 BATTERY 灯，但框架的电池灯**仍然不亮**（`dumpsys lights` 里 battery light color=00000000）。
- 根因：`hardware/rockchip/light_aidl/Lights.cpp` 的 `addLight()` 用 `light.id = _lights.size()` 分配**自增 id**（背光=0、电池=1）；而框架 `LightsService.populateAvailableLights()` 用 `mLightsById.keyAt(i)`（= `hwLight.id`）当作**灯光类型下标**（即假定 id==type，这是 HIDL 时代的约定）。于是电池灯被塞进了下标 1（=KEYBOARD），`getLight(LIGHT_ID_BATTERY=3)` 返回 null → `BatteryService.Led.updateLightsLocked()` 直接 early-return，从不点亮。
- 修复：`addLight()` 改为 `light.id = static_cast<int>(type);`（BACKLIGHT=0、BATTERY=3、NOTIFICATIONS=4，与框架约定一致）。
- 真机验证（先 push 到 /vendor overlayfs + 重启 HAL/zygote，随后已整编进 vendor.img）：
  - 充电 55%：`dumpsys lights` → `Light id=3 color=ffffff00`（黄），`led_r=255` + `led_g=255`（红绿都亮=黄）✓；满电会变绿、低电量红。
  - 手电筒：QS 手电筒开关 ON → `flash-trigger`(gpio1 A3) 与 `flash-en`(gpio1 A4) 均 `out hi`；OFF → `out lo` ✓。
  - 语言 zh_CN、时区 Asia/Shanghai ✓。
- 时区注意：用户刷 8.12/8.13 固件时**没清 /data**，`persist.sys.timezone=GMT` 被持久化覆盖了 vendor 默认值；已在设备上直接 `setprop persist.sys.timezone Asia/Shanghai` 修正（`date` 现为 CST）。清数据全新刷机时 vendor/build.prop 默认即 Asia/Shanghai，无需手工改。

#### 最终完整固件（本轮）
- `/home/steven/update_final_1r1b-m10.img`
- 源文件 `rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261218-143423.img`
- 大小 `1,766,044,120` 字节；**MD5 `75ac031d8068a9554c7d184e68f2ce07`**
- `boot.img` MD5 `16a0ae1edb9926e874713bbd7d9e1441`；`resource.img` MD5 `612769d72cdd873f10a94c97b256119b`；`uboot.img` 不变 `39d3ea7c13c09fda54b4f99f4d02f950`
- 灯光 HAL 二进制 `out/target/product/rk3399_t/vendor/bin/hw/android.hardware.lights-service.rockchip` MD5 `e628f55840564acb8b66dd6b24a1b3d4`（已含 id==type 修复，打进 vendor.img）
- 内容 = 8.12(中文/中国时区) + 8.13(充电灯 gpio-leds + 闪光灯 gpio1 A3/A4) + 本节的灯光 id 映射修复。

#### 待用户确认（物理 LED）
- 充电时 USB 口附近亮黄灯（满电绿、低电红）；点手电筒后摄闪光灯亮；后摄开闪光拍照亮。软件/GPIO 链路已全部验证通过，仅剩肉眼确认 LED 是否实际发光。


### 8.15 关机键组合（loader/recovery）+ 时区固化（2026-12-18 晚）
#### 关机键组合（已从 U-Boot 源码确认）
- U-Boot 板级设备树 `u-boot/arch/arm/dts/rk3399-1r1b-m10.dts` 里**只定义了一个键** `vol-up-key0`（`KEY_VOLUMEUP`，SARADC 通道 1，adc_value 1）。没有音量-、没有独立 recovery 键。
- `arch/arm/mach-rockchip/boot_rkimg.c` 的 `setup_download_mode()`：
  - 按住 音量+ 开机，且检测到 USB VBUS → 进 **Loader/下载模式**（`run_command("download")`）。
  - 按住 音量+ 开机，但**没插 USB**（无 VBUS）→ `reboot_mode=recovery-key` → **Recovery**。
  - `rockchip_get_boot_mode()` 读到 `recovery-key` 返回 `BOOT_MODE_RECOVERY`。
- 结论：**Recovery = 关机后按住「音量+」再按开机键，且不要插 USB 线**；插 USB 会走 Loader。开机状态可用 `adb reboot recovery`。

#### 时区为什么 build.prop 没生效（根因）
- `vendor/build.prop` 已有 `persist.sys.timezone=Asia/Shanghai`，但开机 logcat：
  `SystemServer: persist.sys.timezone is not valid (0); setting to GMT.`
- 即 `SystemServer.java` 启动时读到 `persist.sys.timezone` 的值是 `"0"`（无效），于是框架兜底把它强制改成 `GMT`。所以光改 build.prop 不够。

#### 固化方案（固件级，不用开机脚本）
- 改 `frameworks/base/services/java/com/android/server/SystemServer.java`：无效时不再写死 `GMT`，改为读 `ro.product.default_timezone`（缺省 `GMT`）：
  ```java
  String defaultTz = SystemProperties.get("ro.product.default_timezone", "GMT");
  SystemProperties.set("persist.sys.timezone", defaultTz);
  ```
- `device/rockchip/rk3399/rk3399_t/rk3399_t.mk` 的 `PRODUCT_PROPERTY_OVERRIDES` 增加 `ro.product.default_timezone=Asia/Shanghai`（仅本产品；cm01 不设该属性→仍走 GMT，行为不变）。
- 效果：全新刷机/清数据首次开机，即使 `persist.sys.timezone` 初始无效，也会被设为 `Asia/Shanghai` 而非 GMT。
- 注意：本机 `auto_time_zone=1`（自动时区），但无网络/NITZ，不会覆盖；`isDeviceTimeZoneInitialized()` 对非 GMT 值为 true，不会重初始化。


### 8.16 时区固化后的最终固件（2026-12-18 晚）
- 源码改动（8.15）：`SystemServer.java` 无效时读 `ro.product.default_timezone`；`rk3399_t.mk` 加 `ro.product.default_timezone=Asia/Shanghai`。
- 已确认编入：`vendor/build.prop:168 ro.product.default_timezone=Asia/Shanghai`；`services.jar` 与 `system.img` 内均含字符串 `ro.product.default_timezone`。
- **最终完整固件**：`/home/steven/update_final_1r1b-m10.img`
  - 源文件 `rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261218-161809.img`
  - 大小 `1,766,040,024` 字节；**MD5 `65d1ac671da3303d148e942098cd33ba`**
  - `boot.img` MD5 `6dd8991e45efbca57714d4571dd90115`；`resource.img` `612769d72cdd873f10a94c97b256119b`；`uboot.img` 不变 `39d3ea7c13c09fda54b4f99f4d02f950`
- 本版 = 8.12(中文/中国时区) + 8.13(充电灯 gpio-leds + 闪光灯 gpio1 A3/A4) + 8.14(灯光 HAL id=type) + 8.15(时区框架兜底)。
- 待刷入后确认：清数据/全新开机默认应为 `Asia/Shanghai`（CST）；充电灯、手电筒/闪光灯物理 LED 亮。


### 8.17 U-Boot 按键改为「音量+ = Loader / 音量- = Recovery」（2026-12-18 晚）
- 需求：音量+ + 开机 = Loader；音量- + 开机 = Recovery（不再依赖“插不插 USB”）。
- 改动：`u-boot/arch/arm/mach-rockchip/boot_rkimg.c` 的 `setup_download_mode()` 改为直接读 SARADC 通道 1 原始值判定：
  ```c
  ret = adc_channel_single_shot("saradc", 1, &adcval);   // 失败→0xffff→正常开机
  printf("adc key value = %u\n", adcval);
  if (adcval <= 31)      → run_command("download");      // 音量+ → Loader
  else if (adcval < 700) → env_set("reboot_mode","recovery-key"); // 音量- → Recovery
  else if hotkey...      → 原 fastboot / rockusb 分支
  ```
  依据：设备空闲 ADC 实测 1018（`/sys/bus/iio/devices/*/in_voltage1_raw`），按键时 <0x100；音量+ 沿用旧 U-Boot 已验证的 ≤31，音量- 落在 32~699。
  未改 DTS / rk_key 驱动（直接读原始 ADC，避免 ±30 容差问题）。
- 新 `uboot.img` MD5 `86e558242dee3d72f7255861735f8f07`（旧版 `39d3ea7c13c09fda54b4f99f4d02f950`，保留用于回退）。
- 已确认编入：`strings uboot.img` 含 `adc key value = %u` / `vol+ pressed, entering download mode...` / `vol- pressed, entering recovery mode!`。
- **新完整固件**：`/home/steven/update_final_1r1b-m10.img`
  - 源 `rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261218-172236.img`
  - 大小 `1,766,040,024` 字节；**MD5 `de96deca88732a7ec95fcff791470cde`**
  - `boot.img` `6dd8991e45efbca57714d4571dd90115`；`resource.img` `612769d72cdd873f10a94c97b256119b`；`uboot.img` `86e558242dee3d72f7255861735f8f07`
- 刷法建议：只刷 uboot 分区即可（RKDevTool 下载镜像：uboot.img @ 0x4000 / 或整包），不必清数据。
- 风险与回退：这是引导层改动。若开机异常（一直进 Loader/Recovery），用 Maskrom + RKDevTool 重刷旧 `uboot.img`（`39d3ea7c13c09fda54b4f99f4d02f950`）即可恢复。串口(COM19)会打印 `adc key value = N`，可据此核对实际原始值。
- 待用户测试：关机后「音量+ + 开机」→ Loader；「音量- + 开机」→ Recovery；不按键 → 正常开机。


### 8.18 电池卡 81% 修复 + U-Boot 按键 + 整包（2026-12-19 凌晨）
#### U-Boot 按键（已验证用户可用）
- 8.17 的 raw-ADC 方案实测有效：关机后「音量+ + 开机 → Loader」「音量- + 开机 → Recovery」，已用户确认。uboot.img `86e558242dee3d72f7255861735f8f07`。

#### 电池卡 81%（已修复并实机验证）
- 现象：插电一直 81%~82%，"充不进去"。
- 诊断：`dmesg` 显示 `rk818-bat: dsoc=81, rsoc=100, st=finish`，即**电池实际已充满（rsoc=100、充电 finish、4.3V）**，但显示值 dsoc 卡在 81。
- 根因：`rk818_bat_finish_algorithm()` 在充满后按 `soc_sec = fcc*3600/100/FINISH_CHRG_CUR1(=1000mA)` 每 1% 爬 284 秒，81→100 要约 90 分钟；且中途只要掉出 CHARGE_FINISH 就重置，所以长期卡住。
- 修复：`kernel-5.10/drivers/power/supply/rk818_battery.c` 的 `rk818_bat_finish_algorithm()` 里，当 `di->rsoc >= 100`（物理充满）直接 `di->dsoc = 100` 并打印 `battery full: dsoc forced to 100`，不再慢爬。
- 实机验证：dd 新 boot.img 后重启，`capacity=100`、`status=Full`。新内核 Image MD5 `0302e499c1208fe8a55c25760583e0a6`。

#### 闪光灯/手电（未解决，排查中）
- 已排除：I2C 总线上无闪光灯驱动芯片（只有 rk818/syr827/828/dw9714/imx258/rt5651/gc2375h/wacom/lis3dh/fusb302/bq27500/fts）。
- 已实测：对 gpio1_A3、gpio1_A4、gpio3_A4、gpio3_B1 及各种组合（C1~C9）拉高，后摄闪光灯**全都不亮**。
- 关键线索：`vcc_cam` 相机供电在相机未运行时为 `disabled`（`/sys/class/regulator/regulator.5`）。手动拉 GPIO 时相机没开、供电没上，闪光灯可能无供电。**（2026-12-19 更新：已用相机 App 开闪光拍照验证，仍不亮，见 8.19 / 0.5）**
- 待定（已被 8.19 更新）：相机开闪光拍照仍不亮 → 方向转为硬件或 ISP 硬件闪光脉冲问题；下一步先拿原厂 Android 7 机对比测试。

#### 本版完整固件
- `/home/steven/update_final_1r1b-m10.img`
- 源 `rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261219-002530.img`
- 大小 `1,766,040,024` 字节；**MD5 `09aeb85384a49b456970b6c84cee9f8e`**
- `boot.img` `9a279b176ce99f6698b8e50f146b053f`；`uboot.img` `86e558242dee3d72f7255861735f8f07`；`resource.img` `612769d72cdd873f10a94c97b256119b`
- 含：中文/中国时区 + 充电灯 + 闪光灯gpio(待定) + 灯光HAL + 时区兜底 + U-Boot 音量键 + 电池 dsoc 修复。


### 8.19 交付状态整理与闪光灯逆向结论（2026-12-19）
> **完整交接总览见第 0 节（0.1–0.8），接手 AI 先读第 0 节（最新 12-21 性能进展在 0.6）。** 本节只记录本轮最后进展。

#### 最新固件与设备实测
- 服务器最终完整包：`/home/steven/update_final_1r1b-m10.img`
  - 大小 `1,766,040,024` 字节；**MD5 `09aeb85384a49b456970b6c84cee9f8e`**
  - 源：`rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261219-002530.img`
  - `boot.img` `9a279b176ce99f6698b8e50f146b053f`（内核 Image `0302e499c1208fe8a55c25760583e0a6`，#135）
  - `resource.img` `612769d72cdd873f10a94c97b256119b`；`uboot.img` `86e558242dee3d72f7255861735f8f07`
  - `out/target/product/rk3399_t/vendor/build.prop` 含 `persist.sys.locale=zh-CN`(166)、`persist.sys.timezone=Asia/Shanghai`(167)、`ro.product.default_timezone=Asia/Shanghai`(168)
- 设备实测（serial `2f57e3e5f9d2e06`，adb root）：
  - `/proc/version`：`Linux version 5.10.157+ ... #135 SMP PREEMPT Sat Dec 19 00:21:13 CST 2026`
  - dmesg：`rk818-bat: battery full: dsoc forced to 100 (rsoc=100)`
  - `capacity=100`、`status=Full`；满电 `led_g=255`、`dumpsys lights` `Light id=3 color=ff00ff00`（绿）
  - `persist.sys.locale=zh-CN`、`persist.sys.timezone=Asia/Shanghai`、`ro.product.locale=zh-CN`、`ro.product.default_timezone=Asia/Shanghai`，`date` 为 CST
  - `ro.build.date=Fri Dec 18 16:14:49 CST 2026`，即 system/vendor 仍为 16:14 构建（boot/uboot 为手工 dd 的新版）；尚未整包刷 00:25 最终包

#### 闪光灯/手电（仍未解决）
- 用户反馈：点相机开闪光拍照没用；主要手电筒不亮。
- 已试：gpio1_A3(35)/gpio1_A4(36)/gpio3_A4(100)/gpio3_B1(105) 的 C1~C9 全部常高组合，用户两次确认全不亮。
- 脉冲脚本 `flash_pulse.sh` 因 gpio35/36 未能导出（被占用）只部分执行，P2（gpio3_A4 高 + gpio3_B1 脉冲）也未观察到亮。
- 原厂逆向（`D:\temp\e人e本\RK3399_mid_backup\system.img` 与 `D:\temp\e人e本\adapt\orig_tablet.dts`）：
  - `cam_board.xml`：后摄 Internal，`FlashEn=RK30_PIN3_PA4`、`FlashTrigger=RK30_PIN3_PB1`（gpio3 4/9 = 5.10 的 100/105）
  - 原厂 4.4 DTB：`isp-flash-trigger=GPIO1_A3`、`isp-prelight=GPIO1_A4`（5.10 的 35/36），另有 `isp_flash_trigger_as_gpio` / `isp_flash_as_trigger_out` pinctrl 功能
  - 原厂 `camera.rk30board.so` 走 CameraHal v1 `rk_camsys` 的 ISP 硬件闪光（`CIF_FLASH_CMD` 脉冲），不是普通 GPIO 常高；Android 13 的 rkisp1 没有该路径；现有 `rk_gpio_flash` 只是 GPIO 电平驱动
  - 新目录 `D:\temp\e人e本\原始安卓7.1备份\` 内有 `ereb-m10.img`、`fdt`、`1r1b-dmesg.log` 可继续分析
- 结论：物理灯不亮的原因尚未定位；可能是 (1) 闪光灯 LED/升压硬件故障或未贴，(2) 需 ISP 硬件闪光脉冲/专用触发，(3) pinmux/引脚极性不对。
- **下一步**：先拿原厂 Android 7.1.2 机（serial 曾为 `M10105HHZA000063`）用原厂相机开闪光拍一张，判断硬件好坏：
  - 原厂也不亮 → 硬件问题，软件结案；
  - 原厂亮 → 硬件正常，移植/实现 rkisp1 的 ISP 硬件闪光触发（参考原厂 4.4 `/home/steven/rk-board-dev/android8.1/android-8.1-source/kernel/` 的 `rk_camsys`/`CIF_FLASH_CMD`）。
- 详细现状、清单、已验证/待确认/未修分类见 **第 0 节**。


### 8.20 充电指示灯：拔线即灭（2026-12-19 晚，已实机验证）
- 用户反馈："充电那儿的灯是不是应该拔了数据线灯就灭了，你这一直常亮谁受得了啊"。
- 根因：`rk818_battery.c` 的 `POWER_SUPPLY_PROP_STATUS` 在 `dsoc==100` 时**无条件**上报 `FULL`；Android 13 `BatteryService$Led.updateLightsLocked()` 把 `STATUS_FULL` 当作常亮绿灯（不检查充电器是否在线）。
- 修复：
  - `kernel-5.10/drivers/power/supply/rk818_battery.c`：`POWER_SUPPLY_PROP_STATUS` 只在 `rk818_bat_get_charge_state(di)`（ac/usb online）为真且 `dsoc==100` 时报 `FULL`；在线未满报 `CHARGING`；离线一律 `DISCHARGING`。
  - `rk818_bat_power_supply_changed()` 增加 `old_charging` 状态变化判断，插拔立即触发 `power_supply_changed()`。
  - `kernel-5.10/drivers/power/supply/rk818_charger.c` 的 `rk818_cg_set_chrg_param()` 末尾用 `power_supply_get_by_name("battery")` + `power_supply_changed()` + `power_supply_put()` 立即通知电池 psy。
- 实机验证（内核 #136/#137；设备端采样脚本 `/data/local/tmp/led_unplug.sh`，每 0.5s 记录 `usb/online`、`battery/status`、`led_r/g/b`）：
  - 插线：`usb/online=1`、`status=Charging`、`led_g=255`（绿灯）
  - 拔线（1 秒内）：`usb/online=0`、`status=Discharging`、`led_g=0`（灯灭）
  - 插回：`status=Charging`、`led_g=255`
  - 用户肉眼确认："拔线灯就灭了"。

### 8.21 手电筒/闪光灯：找到使能脚 + 改为 I2C 驱动（2026-12-19 晚，已实机验证）
- 结论：**硬件是好的**。闪光灯/手电筒是一颗 I2C 控制的 LED 驱动芯片（AW36518 / SY7803 类，7 位地址 **0x63**，挂在 **i2c4 = ff3d0000**）。原厂 7.1 内核 `camsys_mrv_flash_trigger_cb()` 直接写 `reg 0x01`：**0x80=灭、0x8b=手电筒、0x8f=闪光**（k71.elf 反汇编确认；7.1 dmesg 有 `Flash mode(0)`/`flash_trigger/torch off` 且无 i2c 写失败日志）。
- **根因**：芯片被 **`gpio2_6`**（原厂 `cam_board.xml` 里的 `VCMGpioPwdn = RK30_PIN2_PA6`）关断。5.10 内核从不驱动这个脚（`rk_gpio_flash` 只用 gpio1_A3/A4），芯片在总线上完全不应答（`i2cdetect` 0x63 无 ACK）。把 gpio2_6 拉高后 0x63 立刻 ACK。
  - 实测：**只有 gpio2_6 高电平是必需的**；`VCMGpioPower = RK30_PIN2_PA5`(gpio2_5) 高低都无所谓；cam_board.xml 里的 `FlashEn/FlashTrigger`(gpio3_A4/gpio3_B1) 与本芯片无关（拉高拉低都不影响 I2C）。
- 修复：
  - `kernel-5.10/drivers/media/i2c/rk_gpio_flash.c`（版本号 00.02.00）：新增可选 I2C 通道 + 上电使能脚
    - DT 属性：`flash-power-gpios`、`rockchip,flash-i2c-bus`、`rockchip,flash-i2c-addr`
    - 模式寄存器 `0x01`：`0x80` off / `0x8b` torch / `0x8f` flash；V4L2 `LED_MODE=TORCH` → 写 0x8b；`LED_MODE=FLASH` 只 arm（保持灭），`STROBE` 才写 0x8f 并按 timeout 自动关
    - 旧的 `flash-en-gpios` / `flash-trigger-gpios` GPIO 路径保留（改为 optional，兼容其它板）
  - `arch/arm64/boot/dts/rockchip/rk3399/rk3399-1r1b-m10-camera.dtsi`：
    - `gpio-flash`：`flash-power-gpios = <&gpio2 6 GPIO_ACTIVE_HIGH>;` + `rockchip,flash-i2c-bus = <4>; rockchip,flash-i2c-addr = <0x63>;`（去掉原来的 gpio1 A3/A4）
    - `flash_gpios` pinctrl 改为 `<2 RK_PA6 RK_FUNC_GPIO &pcfg_pull_none>`
- 验证（内核 #137，内核 Image MD5 `35991f05abce5d56a9d8d2c762de0fff`）：
  - dmesg：`gpio-flash: flash LED driver IC on i2c4 @ 0x63` / `probing successful`（无 \"did not answer\" 警告）
  - `/dev/v4l-subdev4` = `m00_b_gpio-flash_led0`；`/data/local/tmp/flashtool /dev/v4l-subdev4 torch` → **灯亮**（用户确认）
  - **系统下拉快捷设置\"手电筒\" → 灯亮**（用户确认）
- 拍照闪光灯：驱动已支持（`LED_MODE=FLASH` + `STROBE` 写 0x8f），硬件通路已打通；但**相机 App 本身仍有问题**（`vendor.camera-provider-2-4` 打开相机时 signal 13 崩溃），属另一待修项，尚未验证拍照闪光。
- 排查方法备忘（避免重复走弯路）：
  - 0x63 不应答 **不是总线速度问题**：已用 5kHz 软件 bit-bang（gpio1_B3=SDA / gpio1_B4=SCL）验证，lis3dh(0x19) 能读回 0x33，0x63 仍 NAK。
  - RK3399 pinctrl 寄存器：bank1(gpio1) 的 **iomux 在 PMUGRF(0xff320000) 的 0x10..0x1c**（0xa0/0xa8 是驱动强度寄存器，不是 mux）；bank2/bank3 的 iomux 在 GRF(0xff770000) 的 **0xe000 / 0xe010**；bank3 iomux 寄存器 0xe010/0xe014。
  - 之前"16 种 GPIO 组合全不亮"的结论本身没错——芯片根本没上电，拉 GPIO 当然不亮。
- 临时工具（服务器 `/home/steven/flashtest/`，源码同目录）：`flashtest.ko`、`i2cbit.ko`、`flashprobe2.ko`、`otgtest.ko`；`/home/steven/flashtool`（静态 aarch64，V4L2 闪光灯子设备 off/torch/flash/strobe）；设备端 `/data/local/tmp/i2ctool`。

### 8.22 USB 大口外接网卡/蓝牙不工作 + 屏幕闪烁（排查中，未修复）
- 详见 **0.5**（现象/已查明/推断/下一步）。要点：`otg_switch`（rk818 OTG_SWITCH）从未被打开 → 大口无 5V；插电脑时 5V 从 PC VBUS 借、过载 → 屏幕闪 + USB `-71`；`rk818_charger.c` 只在 extcon `EXTCON_USB_VBUS_EN` 时打开 `otg_switch`，而大口（EHCI host0）没有 extcon 事件。
- 已确认 `rockdev/boot.img`/DTB 与原厂差异：`u2phy0_host { phy-supply = <&vcc5v0_host>; }`、EHCI/OHCI host0 使能——与原厂 7.1 一致，不是配置写错。

### 8.23 最终固件与编译机全量构建（2026-12-19 晚）
- 全量构建脚本：`/home/steven/build_full_firmware.sh`（已实跑通过，日志 `/home/steven/build_full_firmware.log`）
  1. `kernel-5.10`：`make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- LLVM=1 LLVM_IAS=1 Image -j16`（必须 `export PATH=$ROOT/prebuilts/clang/host/linux-x86/clang-r450784d/bin:$PATH`）
  2. `make ... rockchip/rk3399/1r1b-m10.dtb -j16` → `bash scripts/mkimg --dtb rk3399/1r1b-m10.dtb`
  3. `cp -f kernel-5.10/arch/arm64/boot/Image out/target/product/rk3399_t/kernel`
  4. `u-boot/scripts/pack_resource.sh ../kernel-5.10/resource.img` → 拷回 `kernel-5.10/resource.img`
  5. `source build/envsetup.sh && lunch rk3399_t-userdebug` → `./build.sh -A`
  6. `./build.sh -u` → 最新 `rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-*.img`
  7. 复制为 `/home/steven/update_final_1r1b-m10.img` 并打印 MD5
- 本次结果（2026-12-19 22:10）：
  - `/home/steven/update_final_1r1b-m10.img`：`1,766,040,024` 字节，**MD5 `595c0775093a4eb7091ac272d00c9687`**
  - 源：`rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261219-221048.img`
  - 分区：`boot.img` `617294c7a1483d60bfacdd08a9f56fe0`（内核 #137，Image `35991f05abce5d56a9d8d2c762de0fff`，boot 内已校验含 `flash-power-gpios` 与新 DTB）；`resource.img` `380da8fa9690196a8126fd0d2f2bd703`；`uboot.img` `86e558242dee3d72f7255861735f8f07`；`super.img` `c3165a9f2052af4dca07fbd0dca47768`
  - 备份：`/home/steven/update_final_1r1b-m10_20261219_2026_7b0c36.img`（20:26 打包版，MD5 `7b0c36b70408f8767808f62136e05bf8`）
- 设备端当前只手工刷了 `boot.img`（内核 #137，MD5 `159a9bcde4ee9e6a8011b3d4797044ff`，与最终包 boot 内容一致、仅打包时间戳不同）；整包待刷。


### 8.24 相机 App 打开崩溃（vendor.camera-provider-2-4 signal 13）修复 + 闪光灯时间戳 ioctl（2026-12-20）
- 现象：点击相机 App 偶尔/首次打开时提示"相机发生错误 无法连接到相机"；`dmesg` 见
  `init: Service 'vendor.camera-provider-2-4' (pid xxx) received signal 13`，init 自动重启 provider，第二次打开通常恢复；无 tombstone（SIGPIPE 不入 debuggerd）。
- 根因：camera provider 进程（32 位 ARM `/vendor/bin/hw/android.hardware.camera.provider@2.4-service`）内某处向已关闭的 pipe/socket 写入触发 SIGPIPE（默认动作=杀进程）。
  rkaiq `ipc_server/socket_server.cpp` 多处 `send(..., 0)` 无 `MSG_NOSIGNAL`；服务本身也没有忽略 SIGPIPE。
- 修复：
  - `hardware/interfaces/camera/provider/2.4/default/service.cpp`：`main()` 开头 `signal(SIGPIPE, SIG_IGN);`
  - `external/camera_engine_rkaiq/ipc_server/socket_server.cpp`：3 处 `send(..., 0)` 改为 `send(..., MSG_NOSIGNAL)`（防御性）
- 顺带修复：`external/camera_engine_rkisp`（32 位）每帧报 `get RK_VIDIOC_FLASH_TIMEINFO failed. cmd = 0x800856c0`。
  原因：32 位用户态发的是 compat 命令（`_IOR('V',0xc0,struct old_timeval32)`，0x800856c0），
  内核 `rk_gpio_flash.c` 只实现了 64 位 `.ioctl`，没有 `.compat_ioctl32`。
  - `kernel-5.10/drivers/media/i2c/rk_gpio_flash.c`：增加 `RK_VIDIOC_COMPAT_FLASH_TIMEINFO` compat 处理（照搬 aw36518.c 写法），挂到 `v4l2_subdev_core_ops.compat_ioctl32`。
- 实机验证（内核 #140 + 新 provider，`adb remount` 推送 service 后 `setprop ctl.restart vendor.camera-provider-2-4`）：
  - 相机 App 打开正常出现实时预览（截图确认），logcat 有 `onCameraOpened` / `configure_streams` / `EXIT-configStreams`，无 `signal 13`；
  - 点快门拍照成功（JPEG 4096x3072，编码 ~1.1MB，provider 存活）；
  - logcat 不再出现 `RK_VIDIOC_FLASH_TIMEINFO failed`。
- 注：拍照闪光灯（V4L2 FLASH/STROBE 写 0x8f）驱动已就绪（8.21），但未让用户实测闪光拍照。

### 8.25 USB 大口（host0）外接设备 + 闪屏：本轮排查与改造（2026-12-20）
**本轮结论（实测）**
1. **USB 大口供电只受 `otg_switch`（rk818 OTG_SWITCH，`RK818_DCDC_EN_REG` bit7）控制**：
   - 5.10 默认 `otg_switch=disabled`、`vcc5v0_host=enabled`、`boost_otg=enabled` → 电池下大口无 VBUS（U 盘/网卡完全不识别；插电脑时 VBUS 由 PC 经 VBUS 轨倒灌，弱且脏 → `-71` + 闪屏）。
   - 强制打开 `otg_switch`（升压 5V）后：电池下 U 盘正常识别可用、Realtek 网卡（0bda:c820, 802.11ac NIC）USB 层枚举成功、屏幕不闪。
   - 已用 `hostvbus.ko`（vcc5v0_host=on, otg_switch=off）+ `hostphy.ko`（确认 GRF 0xe458=0x7d1 主机 PHY 已上电）验证：仅开 vcc5v0_host 仍无 VBUS，必须 `otg_switch` 开。
2. **改造（内核 #138~#140）**：
   - DT `1r1b-m10.dts`：battery 节点加 `rockchip,host-vbus-boost;`；`vcc5v0_host` 去掉 `regulator-always-on`，改由 rk818-charger 管理；`u2phy0_host` 去掉 `phy-supply`。
   - `rk818_charger.c`：新增 `host_boost_work`（每 1s）：
     - 充电中（usb_in/ac_in/dc_in）→ 关闭 otg5v 与 vcc5v0_host（避免和 PC VBUS 打架/闪屏），正常充电；
     - 未充电且 `usb_host_devs>0`（USB 设备已枚举）→ 保持 otg5v+vcc5v0_host 开；
     - 未充电且无设备 → 每 1s 做一次 150ms 的"关升压探 VBUS"（读 `RK818_VB_MON_REG` 的 `PLUG_IN_STS`）：有外部 VBUS → 切换充电模式（`EXTCON_USB_VBUS_EN=0` 让 PHY 做 BC1.2 识别 + 5s 保持）；无外部 VBUS → 恢复升压。
     - `rk818_cg_set_otg_power(ON)` 在 host_vbus_boost 模式下不禁用插拔 IRQ，800ms 内忽略自触发 plug-in。
     - 注册 `usb_register_notify` 统计 host 口已枚举设备数（`usb_host_devs`）。
   - `drivers/usb/dwc3/gadget.c`：`DWC3_DEVICE_EVENT_RESET` 时调用 `rk818_charger_ext_vbus_event()`（`CONFIG_CHARGER_RK818` 保护），
     用于"电池+USB 设备在工作时插入 PC"场景：DWC3 看到主机 reset → 立刻关闭 host boost 并转充电模式（实测 dmesg: `host-boost: external host detected -> charger mode` → `pmic: plug in` → `usb=1` 充电）。
   - `rk818_charger.c` 里 `extcon_set_state_sync` 在本树 `extcon.h` 无声明（但驱动已导出），文件顶部加了 extern 声明。
3. **实测（#138~#140）**：
   - 纯电池：拔掉 micro-USB 约 4-6 秒后自动开启 otg5v，插 U 盘 → 识别可用（用户确认），屏幕不闪。
   - 插 PC：正常充电（`usb=1 Charging`），无 U 盘时无闪屏。
   - U 盘插着 + 插回 PC：dmesg 显示 DWC3 检测到外部主机 → 关闭升压 → BC1.2 SDP → 开始充电；U 盘因大口断电而断开。
4. **仍未解决/限制**：
   - **充电时 USB 大口不可用**（硬件上大口 VBUS 与 PC VBUS 共轨，同时开 otg_switch 会顶电/冲突；当前策略是充电优先）。
   - **闪屏**：只要 U 盘/网卡物理插在大口上，且平板通过 micro-USB 接地到电脑（充电/ADB，甚至只外壳碰 GND），屏幕就闪；
     已逐一排除：Wacom 驱动 unbind（仍闪）、EHCI/OHCI unbind（仍闪）、充电输入限流改回 450mA（仍闪）、host VBUS 开/关（都闪）。
     对照：**同型号安卓 7.1 老机（M10105HHZA000697）在同样"接电脑+插 U 盘"下不闪**，且老机 U 盘可用时读到的电源状态为
     `boost_otg enabled / otg_switch disabled / vcc5v0_host enabled`（reg 0x23=0x5f，但 4.4 regmap debugfs 可能是缓存值，不一定反映硬件）。
     推测：闪屏是"外设插着但大口未上电"时的漏流/地环路干扰（或 5.10 显示/EMI 差异），需进一步硬件定位或参照老机把大口改成常供电方案。
   - **USB 无线网卡不能用（驱动缺失）**：用户的两个 Realtek 网卡 `0bda:8179`/`0bda:c820`（RTL8821CU 系列）在 USB 层可枚举，
     但本内核树 `drivers/net/wireless/rockchip_wlan/` 与 `external/wifi_driver/` 只有 rtl8723cs/rtl8822cs/rtl8822es/rtl8852be/aic8800/bcmdhd 等，**没有 rtl8821cu（USB）驱动**；
     需另行移植 Realtek rtl8821cu 外置驱动（或换用内核已支持的网卡）。USB 蓝牙走 `CONFIG_BT_HCIBTUSB=y`（含 RTL 支持），供电正常后应可用（未专门验证）。
   - 安卓 7.1 老机仅作只读参考（用户明确不允许改动老机），已读取其内核 4.4.83 #566、regulator 状态、rk818 reg 映射等。
5. **测试模块（服务器 `/home/steven/flashtest/`，设备 `/data/local/tmp/`）**：`hostvbus.ko`（参数 vbus/otg 开关两个 regulator）、`hostphy.ko`（读/写 GRF 0xe458 主机 PHY suspend 位并打印 e450/e454/e2ac 等）、`grfdump.ko`、`otgtest*.ko`、`i2cbit.ko` 等。

### 8.26 最终固件（2026-12-20 10:15 全量构建）
- 全量脚本 `/home/steven/build_full_firmware.sh` 实跑通过（日志 `/home/steven/build_dec20c.log`）。
- `/home/steven/update_final_1r1b-m10.img`：`1,766,040,024` 字节，**MD5 `f645485659acf1c21ee50bfb5ab8aab6`**
  - 源：`rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261220-101500.img`
  - 分区：`boot.img` `14edca8aee63fff9882203d4b597e0b2`（内核 #140，2026-12-20 10:12:03，含 8.20/8.21/8.25 内核改动）；
    `resource.img` `c1c7cb426321cc58de046c1287f280cd`；`uboot.img` `86e558242dee3d72f7255861735f8f07`；`super.img` `f05d6e962fdc1d77f3f7dd0313852d58`（含 8.24 provider/服务修改）
- 设备当前：手工 dd 的 boot.img `14edca8a...`（内核 #140），相机/手电筒/充电灯已实测；整包待刷。


### 8.27 闪屏新证据（U-Boot 首屏即闪）+ 充电下 USB-A 枚举失败定位 + host-boost 策略回归修复（2026-12-20 下午）
**用户补充的关键现象**：USB 大口插着外设（无论 U 盘还是 USB 鼠标）并且 micro-USB 连着电脑时，**开机 U-Boot 第一屏就开始闪**
（早于 Linux/Android），说明闪烁不是 Android 内核某个驱动造成的。

**对照与实测（只读对照原厂 7.1 老机 `M10105HHZA000697`，未改动老机）**
- 老机：micro-USB 连电脑充电 + 大口插 U 盘（`1-1` SKhynix H28S9O302BMR）正常枚举、不闪；`/sys/kernel/debug/gpio` 中
  `vcc5v0_host`（gpio4-25）持续 `out hi`；直接读 RK818 硬件寄存器 `0x23=0x5f`（bit4 BOOST=1、bit5 LDO9/vcc_sd=0、bit6 SWITCH=1、bit7 OTG=0），
  `0x54=0x6c`（5.0V）、`0x3a=0x0a`（BOOST_ILMIN 125mA）、`0xa1=0xf0`（450mA）；拔掉老机 micro-USB 后纯电池下 U 盘仍可用。
- M10（Android 13）干净充电状态下用 `grfrd.ko` / `rkcheck.ko` / `gpiocount.ko` 实测：
  - 仅开 `vcc5v0_host`（GPIO4-25 输出寄存器 DR bit25=1、DDR=1、mux=0）时，**没有任何外设**插在大口：EXT 实际电平稳定 1；
  - **一旦大口插上 U 盘或鼠标**：即使把 EHCI/OHCI 都 unbind、甚至把 RK818 升压关掉（直写 `0x23=0x6f`），
    GPIO4-25 的 EXT 实际电平仍在 1/0 之间以约 **12–16Hz 抖动**（DR 寄存器始终为 1）；拔掉外设后立刻恢复稳定高；
  - 仅靠电脑 VBUS（升压关）时鼠标 LED 仍亮（说明 `vcc5v0_host` 开关能让 PC VBUS 供到大口），但鼠标指针不能动、屏幕仍闪；
    `grfrd.ko` 见 host PHY `e458=0x7d1/0x7d2` 变化、`e2ac=0x09461b80`（`utmi_ls=2`，PHY 看到 FS/LS D+ 上拉）、
    EHCI `PORTSC=0x1401`（CCS=1）但随后 `usb usb1-port1: connect-debounce failed` / `port 1 reset error -110` / `Cannot enable`；
  - 关闭 HDMI 5V（`0x52=0x02`）、把 `0x23/0x3a` 写成与老机一致、降到 80mA 输入限流、停用 Wacom/EHCI/OHCI 等均不改变“充电+外设时闪/不枚举”；
  - **纯电池**（不接电脑）下：U 盘可正常枚举使用，不闪（多次确认；与 #140 原策略在电池下开 otg5v+vcc5v0_host 一致）。
- 结论（推断）：这台 M10 的 USB-A VBUS/外设供电回路在“接电脑（地环路/PC VBUS）+ 大口带载”时存在硬件级(~12–16Hz)振荡/干扰，
  导致屏幕闪（U-Boot 首屏也闪可佐证）以及充电时 USB-A 设备枚举失败；纯电池下只有升压一路供电则正常。原厂 7.1 老机同条件无此现象，
  可能是该机 USB-A 供电/开关电路器件差异或损坏，或两路 5V/地环路在该板上的硬件问题；**仅靠 Android 内核无法根治**。
  使用建议：需要插 U 盘/鼠标等 USB-A 外设时先用纯电池（拔掉 micro-USB）；用电脑充电/ADB 时大 USB 口不要插外设。

**同时修复了 #140 引入的一个策略回归（12:30 固件）**
- 现象：电池下用过大口后（策略会打开 otg5v 并调用 `extcon_set_state_sync(EXTCON_USB_VBUS_EN,true)`），再插回电脑时 DWC3 被切到 host 角色、
  不再识别 PC；charger 检测不到 `usb_in`，`host-boost` 又每 1s 探测并在“没检测到充电器”分支重新打开 otg5v，
  形成“升压开→检测到外部 VBUS 只保持 5s→再次打开”的循环（每 6s 往 VBUS 顶一次 5V，既不充电又有倒灌风险）。
- 修复（`kernel-5.10/drivers/power/supply/rk818_charger.c`，备份 `/home/steven/rk818_charger.c.bak_dec20f`）：
  1. host-boost 路径**不再调用 `extcon_set_state_sync(USB_VBUS_EN, ...)`**（不改变 DWC3/USB 角色，micro-USB 口始终是 peripheral）；
  2. `rk818_cg_host_boost_work` 去掉周期性 150ms 掉电探测/自动重新开升压逻辑：充电中（`usb_in/ac_in/dc_in`）保持 otg5v 关；
     电池中保持 otg5v+vcc5v0_host 常开（如原厂 `vcc5v0_host` always-on 思路）；初始 4s 保持窗口等待开机时先完成充电器检测；
     DWC3 reset 事件触发的 `rk818_cg_ext_vbus_flag` 会关闭升压并释放给 charger 检测；
  3. PMIC 插件中断（`rk818_cg_irq_delay_work`）在 host-boost 开启时：800ms 内自触发仍忽略；超过 800ms 的外部 VBUS 则直接关闭 otg5v，
     不再触碰 extcon，交给正常充电检测流程，避免顶电/循环。
- 新整包已构建：`update_final_1r1b-m10.img`（12:30，MD5 `c32f3fb445b0cef44ec302193a99d0c1`，boot `71f3d57036e713f38b11b2dce962ed07`，super `3dba69036cde70b7c2c2f0929f03f8e1`）；刷入后建议验证：
  - 连电脑开机 → 正常充电（`usb=1 Charging`）；
  - 拔掉电脑等 8–10s → `host-boost: enable otg5v` 后插 U 盘应可识别、不闪；
  - 保持 U 盘插着再插回电脑 → 应关闭升压并恢复充电，不再循环（`pmic: external vbus while host boost on` / DWC3 reset 路径）。

### 8.28 最终固件（2026-12-20 12:30 全量构建）
- 全量脚本 `/home/steven/build_full_firmware.sh` 实跑通过（日志 `/home/steven/build_dec20f.log`）。
- `/home/steven/update_final_1r1b-m10.img`：`1,766,040,024` 字节，**MD5 `c32f3fb445b0cef44ec302193a99d0c1`**
  - 源：`rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261220-123051.img`
  - 分区：`boot.img` `71f3d57036e713f38b11b2dce962ed07`（内核 5.10.157+，含 8.27 策略回归修复）；
    `resource.img` `c1c7cb426321cc58de046c1287f280cd`；`uboot.img` `86e558242dee3d72f7255861735f8f07`；
    `super.img` `3dba69036cde70b7c2c2f0929f03f8e1`
- 设备当前：仍在运行旧 #140 内核（未刷 12:30 新包），测试期间加载的临时模块/PMIC 寄存器改动重启即恢复。


### 8.29 真正根因确认并解决：TTL 串口地环路导致闪屏/USB 异常 + 按原厂 7.1 fdt 全面修正 DTS（2026-12-20 下午）
> **重要更正**：8.27 中关于“这台 M10 硬件 USB-A 供电回路故障”的推断**作废**。实际是 **TTL/串口线（COM19）与 micro-USB 同时接电脑形成地环路**，
> 加上旧 micro-USB 线材接触问题，放大了 USB-A VBUS 开关脚（GPIO4-25）在带载时的抖动；软件/DTS 差异也一并按原厂 7.1 修正。

**最终用户确认（连电脑充电 + 大 USB 口插 U 盘，拔掉 TTL 串口线、使用老机那根 micro-USB 线）**
- “拔掉 TTL 后不闪了”
- 重启后在默认引脚配置（3mA、bias-disable）下系统正常枚举 U 盘（`usb 1-1`）：“不闪，U盘正常”
- 换线过程中先看到鼠标可用（`usb 2-1` OHCI），随后 U 盘也可用（`usb 1-1` EHCI）
- 结论：**插着 TTL 串口线（其 GND 连电脑）时，micro-USB 也连电脑会形成地环路，造成屏幕闪、USB-A 电源脚被拉低/抖动、外设枚举失败或掉线**；
  功能正常时不要同时接 TTL 串口线和电脑 micro-USB（调试串口改纯电池供电或经隔离器）。

**按原厂 Android 7.1 fdt（`D:/temp/e人e本/原始安卓7.1备份/fdt`，MD5 与老机 fdt 完全一致）逐项对比后修正的 DTS**
（内核 `1r1b-m10.dts` / `1r1b-m10-board.dtsi`，备份 `*.bak_dec20g`；U-Boot `rk3399-1r1b-m10.dts`，备份 `*.bak_dec20g`）：
1. **SD 卡**：原厂 DT `dwmmc@fe320000` 为 `disabled` 且 `vcc_sd`(RK818 LDO9) 为 `regulator-always-off`；新 DT 误开 `&sdmmc`、`vcc_sd` always-on。
   已关闭 `&sdmmc`、去掉 `vcc_sd` 的 always-on/boot-on/state-mem（max 3.3V），上电后 LDO9 关闭（RK818 `0x23=0x5f`，bit5=0，与老机一致）。
2. **WiFi/蓝牙**：硬件无 AP6354 模块（原厂 4.4 DT `wireless-wlan`/`wireless-bluetooth` 均 disabled）；新 DT 误设为 okay。已改回 disabled。
3. **FUSB302/Type-C PHY**：原厂无 fusb302 节点、`tcphy0/tcphy1` 均 disabled；新 DT 有 `fusb30x@22`（占 GPIO1_A1）并启用 `tcphy0` + extcon。已将 `fusb30x@22`、`tcphy0`、`cdn_dp` 设为 disabled 并去掉相关 extcon/phys。
4. **PMIC LDO 电压**：恢复原厂值 `vcca3v3_codec`(LDO1) = 3.3V（原新 3.0V/名字 vcca3v0_codec）、`vcc_3v0`(LDO5，gpio1830 IO 域供电) = 3.1V（原新 3.0V）。
5. **耳机/触控笔相关**：原厂耳机检测为 `rk_headset` 用 **GPIO4_A5 (pin5)** + SARADC ch2，旧新 DT 误用 GPIO4_D4(pin28) 给 rt5651 做中断/hp-det。已改回 pin5，启用 `rk_headset`；移除 `rt5651_hp_det`、rt5651 的 GPIO4_D4 interrupt，恢复 `hp_det_active = <0>`，rt5651 pinctrl 只保留 `i2s_8ch_mclk`。
   Wacom 仍为 I2C3 0x09，IRQ/RST = GPIO4_C6/C7(22/23)（轮询驱动），未动。
6. **USB 大口供电**：撤掉自定义 `rk818,host-vbus-boost` 属性和 host-boost 策略；恢复原厂 `vcc5v0_host` fixed regulator `regulator-always-on`、`u2phy0_host { phy-supply = <&vcc5v0_host>; }`；RK818 寄存器上电后与老机一致：`0x23=0x5f`、`0x54=0x6c`；`0x52/0x3a/0xa1` 等由原厂值/驱动决定。
7. **U-Boot DTS**：关闭 U-Boot 里的 `&sdmmc`、`&tcphy0`；`vcc_3v0` 改 3.1V、`vcca3v0_codec` 改名 vcca3v3_codec；U-Boot 阶段不打开 `vcc5v0_host`（去掉 always-on/boot-on，交给内核）。
8. **未改动**：双通道 DSI 5.10 所需的 `dsi,lanes=4`、VOP 时钟链、`dual-channel-swap`、背光 PWM 25us、亮度表、充电灯/手电筒/相机修复保持现状。

**排查中其他已排除项**：把 GPIO4-25 驱动强度改 12mA/开 pull-up 可让带 TTL 地环路时的 U 盘枚举恢复，但只是掩盖地环路；拔掉 TTL 后默认 3mA/bias-disable 即正常，最终 DTS **没有**改驱动强度。
关闭背光/屏幕、降低亮度只改变闪烁观感；停用 EHCI/OHCI、Wacom unbind、关闭充电、关 boost 等均不能消除 TTL 地环路造成的闪屏。
注：测试期间刷入的新 `boot_dtsfix.img`（12:53 内核+新 DTB）和新 U-Boot（MD5 `0f4a7d9560a390c4ccbffc678b50ebbe`）已在设备验证；
15:50 又基于同一源码重新全量打包为最终固件。

### 8.30 最终固件（2026-12-20 15:50 全量构建）
- 全量脚本 `/home/steven/build_full_firmware.sh` 实跑通过（日志 `/home/steven/build_dec20h.log`）。
- `/home/steven/update_final_1r1b-m10.img`：`1,766,031,832` 字节，**MD5 `31e6da593d3d28098577f8e2e37e3d01`**
  - 源：`rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261220-154951.img`
  - 分区：`boot.img` `2d1f26f27a94ead5c2346dd1e867cf8e`；`resource.img` `b96ca7e62853a83c88bd368198eaf6fa`；
    `uboot.img` `0f4a7d9560a390c4ccbffc678b50ebbe`；`super.img` `49b0ec43ace3d2a407029e19a237cd7f`
- 设备当前运行 12:53 测试 boot（`boot_dtsfix.img`）+ 新 U-Boot（`0f4a7d95...`），用户已确认连电脑+U盘不闪、U盘正常；整包待刷入最终版。


### 8.31 Recovery 切换时 logo 结尾闪白线修复（2026-12-20 晚）
- **现象**：音量-+开机键进 Recovery 前，在 logo 结尾处闪横向白线/横线，位置随机；正常进 Android 的同一个 logo 不闪。已确认与 TTL 地环路无关（TTL 已拔、电池+micro-USB 条件下复现）。
- **根因**：`device/rockchip/common/modules/make_boot.mk` 为了让 recovery 显示界面，之前把 recovery 命令行的 `pwm_bl.quiescent=1` 过滤掉了；内核 `pwm_bl` 在 U-Boot→内核面板重初始化阶段就按默认亮度打开背光，把双通道 DSI 重初始化瞬间的白线暴露出来。正常启动因保留 `pwm_bl.quiescent=1`，背光保持关闭直到 Android 灯光 HAL 打开，所以不闪。
- **修改**：
  1. `device/rockchip/common/modules/make_boot.mk`：recovery cmdline 不再 filter-out `pwm_bl.quiescent=1`（boot/recovery 都保留）。
  2. 新增 `device/rockchip/common/rootdir/recovery_backlight.sh`：`sleep 1` 后读 `/proc/cmdline`，仅当包含 `pwm_bl.quiescent=1` 时写 `178` 到 `/sys/class/backlight/backlight/brightness`（对没有该标志的其它产品无动作）。
  3. `device/rockchip/common/rootdir/rootdir.mk`：把该脚本复制到 recovery ramdisk `/system/bin/recovery_backlight.sh`。
  4. `device/rockchip/common/rootdir/init.recovery.rk30board.rc`：新增 `service recovery_backlight /system/bin/sh /system/bin/recovery_backlight.sh`，`on boot` 启动；recovery UI 初始化 DRM/绘制菜单后约 1 秒亮背光。
- **验证**：刷入新 recovery 后用户肉眼确认“白线没了，菜单正常显示”。最终 recovery MD5 `6bc055924618ad0c7442c58d473f7cce`。
- 备份：上述文件 `*.bak_dec20i`（make_boot/rootdir/init.recovery/rtkbt）。

### 8.32 USB WiFi RTL8821CU（Realtek 0bda:c820）驱动与 HAL 识别（2026-12-20 晚）
- **根因**：
  1. 5.10 内核无 USB RTL8821CU 驱动（`rockchip_wlan` 只有 SDIO `rtl8821cs`，`rtw88` 只有 PCI 8821CE；用户网卡为 0bda:c820）；
  2. `frameworks/opt/net/wifi/libwifi_hal/rk_wifi_ctrl.cpp` 只登记了 SDIO `RTL8821CS (024c:c821)`，没有 USB RTL8821CU，导致 `check_wifi_chip_type_string()` 回退成 `APXXX`：WiFi HAL 误加载 `bcmdhd.ko`、wpa_supplicant 走 bcm 配置、启动失败，蓝牙 HAL 也误加载通用 `libbt-vendor.so`（串口）而不是 `libbt-vendor-realtek.so`。
- **修改**：
  - 引入 `morrownr/8821cu-20210916`（Realtek v5.12.0.4 + 社区更新）到 `external/wifi_driver/rtl8821cu/`，设 `CONFIG_RTW_ANDROID = 13`，删除 clang 14 不支持的 gcc-13 警告选项；`external/wifi_driver/Makefile` 增加 `CONFIG_RTL8821CU=m / rtl8821cu/`；驱动自带固件（启动只提示可选 `PHY_REG_PG.txt` 缺失，不影响）。
  - `build_full_firmware.sh` 新增 [3.5/6] 编译 `rtl8821cu`；`vendor/rockchip/common/wifi/wifi.mk` 自动把 `external/wifi_driver/**/*.ko` 打包进 vendor_dlkm（modules.load 增 `8821cu.ko`）。
  - `frameworks/opt/net/wifi/libwifi_hal/rk_wifi_ctrl.cpp`：增加 `RTL8821CU` 的模块名 `8821cu`、路径 `/vendor/lib/modules/8821cu.ko`、HAL `libwifi-hal-rtk.so`，并在 `supported_wifi_devices[]`/`module_list[]` 登记 USB ID `0bda:c820/c821/c82a/c82b/b820/b82b`。
- **验证**：
  - 在运行中的 5.10.157+ 手动 insmod 剥离版 `8821cu.ko` 后生成 `wlan0`（MAC `68:8f:c9:c0:4c:0c`），`ip link set wlan0 up; iw dev wlan0 scan` 搜到多个 AP；
  - 用新 `librkwifi-ctrl.so` 重启框架后 `wifi_load_driver()` 自动加载 `/vendor/lib/modules/8821cu.ko`，`Wifi is enabled`，`cmd wifi list-scan-results` 返回几十个 AP；
  - 用户刷 17:21 整包后确认“WiFi能搜到”；最终正常开机确认 `wlan0` UP、`8821cu` 已加载、WiFi 可扫到热点。

### 8.33 USB 蓝牙 RTL8821C（同网卡 combo）修复（2026-12-20 晚）
- **根因**：主line `btusb`/`btrtl` 在开机 4.7s（`/vendor` 尚未挂载）绑定 0bda:c820 并请求 `rtl_bt/rtl8821c_fw.bin` 失败；Android Bluetooth HAL 应走 Realtek 方案：加载 `libbt-vendor-realtek.so`（由 8.32 的芯片识别触发），通过 `/dev/rtkbt_dev` 与内核 `rtk_btusb` 交互、由用户态下载 `rtl8821c_fw` 并收发 HCI。但树内 `rtk_btusb.c/h` 未编入、且与 5.10/用户态库存在多处不兼容：
  1. 旧代码使用 `usb_interface.pm_usage_cnt`（5.10 已删除）；
  2. `rtk_btusb.h` 的 `getmacaddr()` 使用 `vfs_read/filp_open`（`vfs_read` 未导出、`filp_open` 需 VFS 命名空间）；
  3. 内核 ioctl 定义是 `'H',201..204`，用户态 `libbt-vendor/include/bt_vendor_rtk.h` 是 `_IOW('E',176..178)`/`_IOR('E',180)` 等，导致 `GET_USB_INFO` 返回 `wrong Cmd`；
  4. 内核 `GET_USB_INFO` 把 `usb_info=(vid<<16)|pid` 作为 ioctl 返回值而非 `copy_to_user` 写给用户态，用户态收到 0:0 → `get patch entry error` → 蓝牙 HAL 断言崩溃；
  5. 主line `btusb` 的 Realtek quirk 在 `blacklist_table` 中，`id->driver_info` 初始为 0，必须在 `usb_match_id(blacklist_table)` 之后再判断忽略。
- **修改**：
  - 新增 `external/rtk_btusb/`（复制 `kernel-5.10/drivers/bluetooth/rtk_btusb.c/h` + Makefile）：`pm_usage_cnt` 去除；`getmacaddr` 改用 `kernel_read()` 并加 `MODULE_IMPORT_NS(VFS_internal_I_am_really_a_filesystem_and_am_NOT_a_driver)`；ioctl 数值对齐用户态；`GET_USB_INFO` 改为 `copy_to_user(&usb_info)` 返回 0；补 `DWFW_CMPLT` 和 `SET_ISO_CFG` 分支。
  - `kernel-5.10/drivers/bluetooth/btusb.c`：新增模块参数 `ignore_realtek`（`btusb.ignore_realtek=1`）；在 `btusb_probe()` 完成界面号检查和 `blacklist_table` 查找后，若 `ignore_realtek && (id->driver_info & BTUSB_REALTEK)` 返回 `-ENODEV`，把 Realtek USB BT 交给 `rtk_btusb`。
  - `device/rockchip/rk3399/rp_boards/1r1b-m10-rk3399.mk`（BoardConfig 符号链接）：`BOARD_RTK_BTUSB := true`、`BOARD_VENDOR_KERNEL_MODULES += external/rtk_btusb/rtk_btusb.ko`；`device/rockchip/common/modules/make_boot.mk`：当 `BOARD_RTK_BTUSB=true` 时 cmdline 加 `btusb.ignore_realtek=1`（仅 1r1b-m10）。
  - `device/rockchip/common/rootdir/init.insmod.cfg` 增 `insmod /vendor/lib/modules/rtk_btusb.ko`（文件不存在则脚本自动跳过）；`device/rockchip/common/rootdir/ueventd.rockchip.rc` 增 `/dev/rtkbt_dev 0660 bluetooth net_bt`。
  - `build_full_firmware.sh` 新增 [3.6/6] 编译 `rtk_btusb.ko`（每次 touch 源文件确保重编）；vendor_dlkm 打包 `rtk_btusb.ko`。
  - 固件：`rtk_btusb`/libbt-vendor 用户态使用现有 `/vendor/etc/firmware/rtl8821c_fw` 与 `rtl8821c_config`；`rtkbt.mk` 另把 linux-firmware 的 `rtl_bt/rtl8821c_fw.bin`、`rtl_bt/rtl8821c_config.bin` 复制到 `/vendor/etc/firmware/rtl_bt/`（供主line `btrtl` 备用，本机方案不依赖）。
- **验证**：
  - overlay 测试 `librkwifi-ctrl.so` 后 `dumpsys bluetooth_manager` 由崩溃变为 `enabled: true, state: ON`（rtk_btusb 绑定 1-1:1.0/1.1、`/dev/rtkbt_dev` 正常）；
  - 最终正常开机（新 boot `c187b6...` + 17:21 super）实测：`8821cu` 与 `rtk_btusb` 自动加载、`rtk_btusb` 绑定网卡、`btusb` 无绑定、`/dev/rtkbt_dev` 权限 `bluetooth:net_bt 0660`、`wlan0` UP、WiFi enabled、蓝牙 state ON；用户确认“蓝牙能正常打开并搜到设备，WiFi也能搜到”。
- 备份：`*.bak_dec20j/k/l`；`external/rtk_btusb` 为新增目录。

### 8.34 最终固件（2026-12-20 17:42 全量构建）
- `/home/steven/build_full_firmware.sh` 实跑通过（日志 `/home/steven/build_dec20l.log`）。
- `/home/steven/update_final_1r1b-m10.img`：`1,770,041,816` 字节，**MD5 `55021995eea9bfb7e6bb86b94893bd8b`**
  - 源：`rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261220-174214.img`
  - 分区：`boot.img` `c187b661b7a6634857c1f0a0c331d7ee`；`recovery.img` `6bc055924618ad0c7442c58d473f7cce`；
    `resource.img` `b96ca7e62853a83c88bd368198eaf6fa`；`uboot.img` `0f4a7d9560a390c4ccbffc678b50ebbe`；
    `super.img` `5b81df581257fabe4c9bd092bb712b3a`
- 说明：设备当前验证使用同一份 17:42 `boot.img`（`c187b6...`）+ 17:21 `super.img`（`bea5...`，其中 `rtk_btusb.ko` MD5 与最终包完全一致 `49830cd288fd0c9f9dfa78d491a14ae0`，功能等价）；17:42 最终整包只是按最终源码完整重打（super 因构建元数据时间戳变化 MD5 不同），建议以 17:42 整包为准。
- 设备当前正常开机功能确认：WiFi 能搜到热点、蓝牙能打开并搜到设备、Recovery 无白线、USB 大口 U 盘/鼠标正常、相机/灯光/充电灯正常。


### 8.35 USB WiFi RTL8188EU（0bda:8179，单频 2.4G 纯 WiFi）支持（2026-12-20 晚）
- **网卡识别**：用户后来插入的网卡为 `Realtek 0bda:8179 "802.11n NIC"`，即 **RTL8188EU**（USB 2.0、2.4GHz 802.11b/g/n、无蓝牙、纯 WiFi 单网卡）。`rk_wifi_ctrl.cpp` 早已有 `{"RTL8188EU","0bda:8179"}` 和 `/vendor/lib/modules/8188eu.ko`/`libwifi-hal-rtk.so` 映射，但固件里此前没有编入 `8188eu.ko`，所以插上后 `wifi_load_driver()` 找不到模块。
- **移植与 5.10/clang 适配**：
  - 将 `kernel-5.10/drivers/net/wireless/rockchip_wlan/rtl8188eu`（Realtek v5.7.6.1_36803.20200508）复制为 `external/wifi_driver/rtl8188eu/`，按外部模块构建；固件已内嵌在驱动中（`hal8188e_s_fw.o` / `hal8188e_t_fw.o`），不需要额外固件文件。
  - 修改：
    1. `include/rtw_security.h` / `core/rtw_security.c`：`struct sha256_state` 改名 `_sha256_state`，避免与内核 5.10 `crypto/sha256.h` 冲突；
    2. `os_dep/linux/os_intfs.c`：`ndo_select_queue` 的 `select_queue_fallback_t` 参数仅在 `<5.2` 编译（5.10 为 3 参数）；
    3. `os_dep/linux/ioctl_cfg80211.c`：内核 `>=5.8` 的 cfg80211_ops 用 `.update_mgmt_frame_registrations` 替代 `.mgmt_frame_register`，加兼容 stub 并条件编译；
    4. `os_dep/linux/rtw_proc.h/.c`：`>=5.6` 使用 `struct proc_ops`（`proc_open/proc_read/proc_lseek/proc_release/proc_write`），对 8 个 file_operations 表做双版本兼容；
    5. `include/ieee80211.h`：`extern __inline` 的 `is_multicast_mac_addr/is_broadcast_mac_addr/is_zero_mac_addr` 改 `static inline`，修复 modpost `undefined is_broadcast_mac_addr`；
    6. `os_dep/osdep_service.c`：加 `MODULE_IMPORT_NS(VFS_internal_I_am_really_a_filesystem_and_am_NOT_a_driver)`，供 `filp_open/kernel_read` 使用；
    7. `os_dep/linux/rtw_cfgvendor.c`：`rtw_vendor_cmds[]` 各项补 `.policy = VENDOR_CMD_RAW_DATA`，满足 5.10 `wiphy_register()` 的 vendor command policy 校验。
  - `external/wifi_driver/Makefile` 增加 `CONFIG_RTL8188EU = m / obj-$(CONFIG_RTL8188EU) += rtl8188eu/`；`build_full_firmware.sh` 的 [3.5/6] 步骤同时编译 `rtl8188eu`（`make ... -C ../../../kernel-5.10 M=$PWD CONFIG_RTL8188EU=m modules`）。
  - `vendor/rockchip/common/wifi/wifi.mk` 自动发现 `external/wifi_driver/**/*.ko`，将 `8188eu.ko` 打入 vendor_dlkm，并在 `modules.load` 增 `8188eu.ko`。
- **实测**：
  - 手动 `insmod 8188eu.ko`：绑定 USB `1-1:1.0`，创建 `wlan0`（MAC `10:a4:be:97:4d:b2`），`iw dev wlan0 scan` 搜到 `102` 等 AP；
  - 将构建产出的 `8188eu.ko`（MD5 `984b357fb01f90dccbf8839e2960ff08`，3,013,144 字节）放入 `/vendor_dlkm/lib/modules/` 并重启 Android 框架后：系统 WiFi 自动 `insmod` 加载它，`Wifi is enabled`，`cmd wifi list-scan-results` 返回多个 2.4GHz 热点（`Other_2.4G`、`TP-LINK_6921`、`CMCC-GDbD` 等）。
  - 说明：此网卡是 2.4G 单频 802.11n 纯 WiFi；之前的 RTL8821CU（0bda:c820）combo 网卡支持不受影响。

### 8.36 最终固件（2026-12-20 18:28 全量构建，加入 RTL8188EU 支持）
- `/home/steven/build_full_firmware.sh` 实跑通过（日志 `/home/steven/build_dec20m.log`）。
- `/home/steven/update_final_1r1b-m10.img`：`1,772,999,128` 字节，**MD5 `cecb7e1164f5ff5af94b2667e0118b79`**
  - 源：`rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261220-182841.img`
  - 分区：`boot.img` `e21c7d778d710a470f85f47c20392b6b`；`recovery.img` `00b11c009c3b8b281c26164d5d2888cf`；
    `resource.img` `b96ca7e62853a83c88bd368198eaf6fa`；`uboot.img` `0f4a7d9560a390c4ccbffc678b50ebbe`；
    `super.img` `70ab115f6116384d6b0b7fac4b5cbe30`（含 `8188eu.ko` 3,013,144 字节，MD5 `984b357fb01f90dccbf8839e2960ff08`）。
- 本版在 17:42 版基础上仅增加 RTL8188EU 驱动及其构建/打包；RTL8821CU WiFi+蓝牙、Recovery、USB 大口、相机/灯光/电池等均保持不变。


### 8.37 USB 无线网卡热插拔 / 换卡支持（2026-12-20 晚；其中的公共路径方案已在 8.40 迁移到 `rk3399_t` + SELinux 专用域）
- **用户反馈**：拔掉一张网卡换上另一张后不识别（例如先插 RTL8188EU，再换 RTL8821CU）。
- **根因**：
  1. 开机时 `wifi_load_driver()` 仅按首次检测到的芯片加载一个模块（只加载 `8188eu.ko` 或 `8821cu.ko`），换卡后另一模块未加载，USB 设备枚举但无驱动绑定、无 `wlan0`；
  2. `rk_wifi_ctrl.cpp` 的 `identify_sucess`/`recoginze_wifi_chip` 为静态永久缓存，换卡后仍返回旧芯片或 `APXXX`；
  3. 网卡拔出时 Android 的 `wpa_supplicant`/`wificond`/`WifiVendorHal` 停止，`WifiController` 因 `Recovery has been throttled, disable wifi` 关闭 WiFi，新网卡出现后不会自动重开。
- **修复**：
  - `device/rockchip/common/rootdir/init.insmod.cfg`：开机同时预加载 `8188eu.ko` 与 `8821cu.ko`（两模块无符号冲突，可同时加载；按各自 USB ID 自动绑定）。
  - 新增 `device/rockchip/common/rootdir/wifi_hotplug.sh` + `init.rockchip.rc` 的 `wifi_hotplug` 服务（`sys.boot_completed=1` 启动，root）：
    - 每秒扫描 USB VID:PID（`0bda:8179/0179` → RTL8188EU；`0bda:c820/c821/c82a/c82b/b820/b82b` → RTL8821CU），模块缺失时自动 `insmod /vendor/lib/modules/*.ko`；
    - 读取 `settings get global wifi_on` 判断用户意图：`0` 为用户关闭（不打扰），`1` 为应开启（拔卡导致的框架自动关闭不会把该值改为 0）；
    - 当 `wlan0` 存在但 `cmd wifi status` 未同时包含 `Wifi is enabled` 与 `ClientModeManager` 时，自动 `svc wifi enable`，每 4 秒持续重试直到客户端模式恢复；若状态残留为已开启但无 ClientModeManager，先 disable 再 enable 清理；
  - `frameworks/opt/net/wifi/libwifi_hal/rk_wifi_ctrl.cpp`：`check_wifi_chip_type_string()` 每次重新扫描 SDIO/USB/PCIe，`get_wifi_*` 每次刷新；无设备时若存在 `ro.product.wifi.default` 属性则使用该默认芯片；
  - `device/rockchip/rk3399/rk3399_t/rk3399_t.mk`：增加 `ro.product.wifi.default=RTL8821CU`（仅本产品），无卡开机也选择 Realtek HAL（`libwifi-hal-rtk.so`），后续插入 Realtek 网卡可直接工作；
  - `rootdir.mk` 复制 `wifi_hotplug.sh` 到 `/vendor/bin/`。
- **验证**：
  - 设备上同时加载 `8188eu`、`8821cu`、`rtk_btusb` 无冲突；
  - RTL8821CU `unbind` 模拟拔出 → `wlan0` 消失、`Wifi is disabled`（`wifi_on` 仍为 1）；`bind` 插回 → 守护服务自动 `svc wifi enable`，恢复 `Wifi is enabled` + `ClientModeManager`，扫描成功；
  - `unbind` + `rmmod 8821cu` → 守护服务自动 `insmod 8821cu.ko`，驱动重新绑定、自动恢复 WiFi 并扫描成功；
  - 用户手动 `svc wifi disable`（`wifi_on=0`）→ 守护服务保持 WiFi 关闭不强行打开；`svc wifi enable` 后恢复；
  - 实机物理插拔过程中观察到 U 盘 → 0bda:c820 → 0bda:8179 → 0bda:c820 多次切换，每次新网卡自动绑定并重建 `wlan0`，守护服务自动加载缺失模块并重新启用 WiFi；v3 持续重试修复了换卡后 Android 延迟关闭 WiFi 的瞬时状态；
  - 最终整包已重新构建并确认包含 `wifi_hotplug.sh`、`init.insmod.cfg` 预加载行、`ro.product.wifi.default=RTL8821CU` 及新 `librkwifi-ctrl.so`。
- **备份**：`*.bak_dec20n`。

### 8.38 最终完整版固件（2026-12-20 19:48 全量构建，加入 USB 网卡热插拔/换卡支持）
- `/home/steven/build_full_firmware.sh` 实跑通过（日志 `/home/steven/build_final.log`）。
- `/home/steven/update_final_1r1b-m10.img`：`1,773,003,224` 字节，**MD5 `4cd2dfae739c64d161d9761fb35ecdd3`**
  - 源：`rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261220-194818.img`
  - 分区：`boot.img` `66a6bb0c0dd4d6072b389dc677548f26`；`recovery.img` `bedbdd21b6133ba386408ec08cc6e6dd`；`resource.img` `b96ca7e62853a83c88bd368198eaf6fa`；`uboot.img` `0f4a7d9560a390c4ccbffc678b50ebbe`；`super.img` `85bbc07f4831ef2f9a527a5f100e122a`。
  - 关键模块：`8188eu.ko` 3,013,144 字节 MD5 `984b357fb01f90dccbf8839e2960ff08`；`8821cu.ko` 3,892,224 字节 MD5 `1db61c2fbfdd7284b0f198643174b765`；`rtk_btusb.ko` 108,656 字节 MD5 `49830cd288fd0c9f9dfa78d491a14ae0`。
- 本版在 18:28 版（仅新增 RTL8188EU WiFi）基础上增加 USB 网卡热插拔/换卡支持；其余相机/灯光/电池/Recovery/USB 大口/RTL8821CU WiFi+蓝牙功能保持不变。准出资料包见本地/服务器 `eben-m10-android13`。


### 8.39 USB 开机状态下物理拔插后不再识别：根因修复（PHY 禁止 suspend）+ 删除 `usb_hotplug` 临时方案（2026-12-20 晚）
- **现象**：开机状态下（micro-USB 已连接电脑、adb 正常）拔掉 micro-USB 再插回，电脑端不再出现设备、adb 不恢复，只能重启平板。
- **根因**：拔线后 OTG 状态机进入 idle，`rockchip_usb2phy_power_off()` 置位 PHY suspend；该 PHY 挂起后 UTMI `bvalid`（VBUS 有效）状态不再更新，插回时控制器检测不到新插入，DWC3 不会被 reset/重新枚举。
- **修复**：`kernel-5.10/arch/arm64/boot/dts/rockchip/rk3399/1r1b-m10.dts` 的 `&u2phy0_otg`（`otg-port`）增加 `rockchip,dis-u2-susphy;`，禁止 OTG 路径自动挂起 PHY，保持 VBUS 检测常开。
- **删除临时 workaround**：`usb_hotplug` 脚本、init service 与拷贝规则全部删除（依赖 `setprop sys.usb.config none` → 重建 gadget 的方式不再使用）；`init.rk3399.rc` / `init.rockchip.rc` 均无 `usb_hotplug`。
- **验证**：
  - 编译 DTB 确认包含 `rockchip,dis-u2-susphy`；刷入新 `boot.img` 后 live DTB `/proc/device-tree/syscon@ff770000/usb2-phy@e450/otg-port/rockchip,dis-u2-susphy` 存在。
  - 首轮物理拔插：`extcon0 USB=1→0`、`udc=not attached`；插回后 `dwc3 device reset`、`USB_STATE=CONNECTED/CONFIGURED`，adb 自动恢复，无重启、无 `usb_hotplug` 服务。
  - 连续 2 次复测（监控日志 `/data/local/tmp/usb_replug.log`）：
    - `up=109.75 extcon=[USB=0 ...] udc=not attached` → `up=123.62 extcon=[USB=1 ...] udc=configured`（20:51:16 拔、20:51:30 插回）；
    - `up=138.84 extcon=[USB=0 ...] udc=not attached` → `up=149.27 extcon=[USB=1 ...] udc=configured`（20:51:46 拔、20:51:56 插回）；
    - 此后持续 `USB=1 ... udc=configured usb=adb`；dmesg 对应 `dwc3 fe800000.usb: device disconnect` → `device reset` → `USB_STATE=CONNECTED` → `USB_STATE=CONFIGURED`。
  - 用户确认又完成 1~2 次拔插均正常恢复；累计 3 次物理拔插全部自动恢复。

### 8.40 `wifi_hotplug` 迁移到 `rk3399_t` 私有目录 + 专用 SELinux 域（2026-12-20 晚）
- **背景**：此前 `wifi_hotplug.sh` 放在 `device/rockchip/common/rootdir/`、service 加在公共 `init.rockchip.rc`，且以 init 域运行；虽逻辑可用但会触及 `cm01-rk3399` 共享路径且缺少专属 SELinux 域。
- **修改**：
  1. 脚本迁至 `device/rockchip/rk3399/rk3399_t/wifi_hotplug.sh`（删除 common 下的旧文件）；
  2. `device/rockchip/rk3399/init.rk3399.rc` 新增：
     ```rc
     service wifi_hotplug /system/bin/sh /vendor/bin/wifi_hotplug.sh
         class main
         user root
         group root system
         seclabel u:r:wifi_hotplug:s0
         disabled

     on property:sys.boot_completed=1 && property:ro.product.device=rk3399_t
         start wifi_hotplug
     ```
  3. `device/rockchip/rk3399/rk3399_t/rk3399_t.mk` 的 `PRODUCT_COPY_FILES` 负责拷贝 `wifi_hotplug.sh` 到 `/vendor/bin/`（不再经 common `rootdir.mk`）；
  4. 撤销 `device/rockchip/common/rootdir/init.rockchip.rc` 与 `rootdir.mk` 中 `wifi_hotplug` 相关改动（`rootdir.mk` 仅保留 `recovery_backlight.sh` 拷贝）；
  5. 新增 `device/rockchip/rk3399/sepolicy_vendor/wifi_hotplug.te`：
     ```te
     type wifi_hotplug, domain;
     type wifi_hotplug_exec, exec_type, vendor_file_type, file_type;

     permissive wifi_hotplug;
     init_daemon_domain(wifi_hotplug)
     ```
     `device/rockchip/rk3399/sepolicy_vendor/file_contexts` 增加 `/vendor/bin/wifi_hotplug\.sh u:object_r:wifi_hotplug_exec:s0`。
- **验证**：
  - overlay 中临时把 service `seclabel` 改为 `u:r:autosync:s0` 验证启动机制与脚本常驻：`init.svc.wifi_hotplug=running`、进程存在（`sh /vendor/bin/wifi_hotplug.sh`）、logcat 有 `wifi_hotplug: service started`。
  - 最终 vendor CIL 静态确认包含 `(type wifi_hotplug)`、`(typepermissive wifi_hotplug)`、`(typetransition init_33_0 wifi_hotplug_exec process wifi_hotplug)`。
  - 当前 overlay 环境无法验证最终 `u:r:wifi_hotplug:s0`：SELinux policy 在 overlay 挂载前已加载，当前 `/sys/fs/selinux/policy` 不含 `wifi_hotplug`（仍含 `autosync`）。最终整包从新 vendor 分区启动时应生效，待刷入 21:28 整包后以 `ps -AZ | grep wifi_hotplug` 与 `init.svc.wifi_hotplug` 复核。

### 8.41 最终完整版固件（2026-12-20 21:28 全量构建，含 USB PHY 根治 + `wifi_hotplug` 迁移/SELinux）
- `/home/steven/build_full_firmware.sh` 实跑通过（日志 `/home/steven/build_final4.log`，rc=0）。
- `/home/steven/update_final_1r1b-m10.img`：`1,773,003,224` 字节，**MD5 `9dba9540174406d94f1f8f9460a5e088`**
  - 源：`rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-20261220-212802.img`（构建 21:28:02 CST，打包完成 21:28:11 CST）
  - 分区：`boot.img` `0bcb50bf106b9c19d49fdfd11683eeb9`；`recovery.img` `26b0611ad3b0293ea5739ec23c610d2d`；`resource.img` `cc0737cbbe4760a7a8a01ce36d191bec`；`uboot.img` `0f4a7d9560a390c4ccbffc678b50ebbe`；`super.img` `6fc8265c5ea14107df62d4a2e0179cdd`。
  - 关键模块：`8188eu.ko` 3,013,144 字节 MD5 `984b357fb01f90dccbf8839e2960ff08`；`8821cu.ko` 3,892,224 字节 MD5 `1db61c2fbfdd7284b0f198643174b765`；`rtk_btusb.ko` 108,656 字节 MD5 `49830cd288fd0c9f9dfa78d491a14ae0`；`wifi_hotplug.sh` 3,207 字节 MD5 `6ec8053e94afb0d43ff47143b9b520da`。
- 本版在 19:48 版（热插拔 v3，8.38）基础上：修复 USB 物理拔插后不识别并删除 `usb_hotplug`；`wifi_hotplug` 迁入 `rk3399_t` + 专用 SELinux 域；其余相机/灯光/电池/Recovery/USB 大口/RTL8821CU/RTL8188EU/热插拔功能保持不变。
- 设备当前仍为 overlay 测试环境（见 0.2），**尚未刷入本 21:28 整包**；待刷入并清除 `/mnt/scratch` overlay 后复测最终 SELinux 标签与整包状态。
