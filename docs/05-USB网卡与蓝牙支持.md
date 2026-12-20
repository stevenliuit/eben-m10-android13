# 05 USB 无线网卡、蓝牙与热插拔支持

## 1. 已实机验证的 USB 网卡

| 网卡 | USB VID:PID | 无线规格 | 内核模块 | 用户态 HAL / 固件 | 实机验证 |
|---|---|---|---|---|---|
| Realtek **RTL8188EU**（`802.11n NIC`） | `0bda:8179`（驱动同时登记 `0bda:0179`） | USB 2.0，2.4GHz 单频 802.11b/g/n，**纯 WiFi，无蓝牙** | `8188eu.ko`（Realtek v5.7.6.1_36803.20200508；固件内嵌 `hal8188e_s_fw.o`/`hal8188e_t_fw.o`） | `rk_wifi_ctrl` → `libwifi-hal-rtk.so`；Realtek HAL | 自动加载 `8188eu.ko`，`wlan0` 建立（示例 MAC `10:a4:be:97:4d:b2`），`iw`/`cmd wifi list-scan-results` 扫到多个 2.4G AP |
| Realtek **RTL8821CU**（`802.11ac NIC`，WiFi+BT combo） | `0bda:c820`（另登记 `c821`、`c82a`、`c82b`、`b820`、`b82b`） | USB 2.0/3.0，2.4G + 5G 802.11ac，WiFi + 蓝牙 combo | WiFi：`8821cu.ko`（Realtek v5.12.0.4 + morrownr 20210916 更新）；蓝牙：`rtk_btusb.ko`（Realtek 4.1.5） | WiFi：`libwifi-hal-rtk.so`；蓝牙：`libbt-vendor-realtek.so` + `/vendor/etc/firmware/rtl8821c_fw`、`rtl8821c_config`；主线 `btusb` 通过 `btusb.ignore_realtek=1` 忽略 Realtek | 用户确认“WiFi 能搜到热点、蓝牙能正常打开并搜到设备”；系统 `Wifi is enabled`、`dumpsys bluetooth_manager` state ON；`rtk_btusb` 绑定 `1-1:1.0/1.1`，`8821cu` 绑定 `1-1:1.2` |

### 1.1 `rk_wifi_ctrl.cpp` 中的登记

- `supported_wifi_devices[]`：
  - `{"RTL8188EU", "0bda:8179"}`、`{"RTL8188EU", "0bda:0179"}`
  - `{"RTL8821CU", "0bda:c820"}`、`c821`、`c82a`、`c82b`、`b820`、`b82b`
- `module_list[]`：
  - `RTL8188EU` → 模块名 `8188eu`，路径 `/vendor/lib/modules/8188eu.ko`，HAL `libwifi-hal-rtk.so`
  - `RTL8821CU` → 模块名 `8821cu`，路径 `/vendor/lib/modules/8821cu.ko`，HAL `libwifi-hal-rtk.so`
- 两个芯片共用 Realtek HAL，因此从一张 Realtek 网卡换到另一张时不需要更换/重载 HAL 库。
- 芯片识别不再永久缓存：`check_wifi_chip_type_string()` 每次重新扫描 `/sys/bus/sdio/devices`、`/sys/bus/usb/devices`、`/sys/bus/pci/devices`；`get_wifi_module_path/arg/hal_name/driver_name()` 每次刷新。
- 产品属性 `ro.product.wifi.default=RTL8821CU`（仅 `rk3399_t`）：当开机时**没有插入任何网卡**，也默认选择 Realtek HAL（而不是 `APXXX` → Broadcom HAL），保证之后热插拔 Realtek 网卡时 HAL 匹配。

## 2. WiFi 驱动适配要点

### 2.1 RTL8821CU（`external/wifi_driver/rtl8821cu/`）

- 来源：`morrownr/8821cu-20210916`（Realtek v5.12.0.4）。
- 配置：`CONFIG_RTW_ANDROID = 13`，移除 Clang 14 不支持的 GCC 13 警告选项。
- 构建：`external/wifi_driver/Makefile` 增加 `CONFIG_RTL8821CU = m / obj-$(CONFIG_RTL8821CU) += rtl8821cu/`。
- 固件：驱动内置；启动时提示可选 `PHY_REG_PG.txt` 缺失不影响功能。
- 产物：`8821cu.ko`（约 3.89MB，随 vendor_dlkm 打包）。

### 2.2 RTL8188EU（`external/wifi_driver/rtl8188eu/`）

- 来源：内核树 `rockchip_wlan/rtl8188eu`（Realtek v5.7.6.1_36803.20200508），复制为外部模块；固件内嵌，无需额外固件文件。
- Linux 5.10 / Clang 适配（详见 `docs/02-修改总览.md` 与源码）：
  1. `struct sha256_state` → `struct _sha256_state`，避免与内核 `crypto/sha256.h` 冲突；
  2. `ndo_select_queue` 的 `select_queue_fallback_t` 参数仅在 `<5.2` 编译；
  3. cfg80211 `>=5.8` 使用 `.update_mgmt_frame_registrations`，增加兼容 stub；
  4. `>=5.6` 使用 `proc_ops`，对 8 个 `file_operations` 表做兼容；
  5. `ieee80211.h` 三个 `extern __inline` 改 `static inline`，修复 modpost `undefined is_broadcast_mac_addr`；
  6. `osdep_service.c` 加 `MODULE_IMPORT_NS(VFS_internal_I_am_really_a_filesystem_and_am_NOT_a_driver)`；
  7. `rtw_cfgvendor.c` 的 30 条 `wiphy_vendor_command` 补 `.policy = VENDOR_CMD_RAW_DATA`，满足 5.10 `wiphy_register()` 校验（此前 `-EINVAL`/无 `wlan0` 的根因）。
- 产物：`8188eu.ko`（strip 后 3,013,144 字节，MD5 `984b357fb01f90dccbf8839e2960ff08`）。

## 3. 蓝牙支持（RTL8821CU combo）

- 内核模块：`external/rtk_btusb/`（复制内核树 `drivers/bluetooth/rtk_btusb.c/h` 并适配 5.10）：
  - 去掉 `usb_interface.pm_usage_cnt`；
  - `getmacaddr()` 改 `kernel_read()` + `MODULE_IMPORT_NS(VFS_internal_...)`；
  - ioctl 数值对齐用户态 `libbt-vendor/include/bt_vendor_rtk.h`：`_IOW('E',176..178)`、`_IOR('E',180)`、`DWFW_CMPLT _IOW('E',179)`、`SET_ISO_MIN_HANDLE _IOR('E',181)`；
  - `GET_USB_INFO` 改为 `copy_to_user(&usb_info)` 返回 0；
  - 补 `DWFW_CMPLT`、`SET_ISO_CFG` 分支。
- 主线 `kernel-5.10/drivers/bluetooth/btusb.c`：新增模块参数 `ignore_realtek`（默认 0）；在 `btusb_probe()` 完成 `blacklist_table` 查找后，若 `ignore_realtek && (id->driver_info & BTUSB_REALTEK)` 返回 `-ENODEV`。本机 cmdline 设 `btusb.ignore_realtek=1`（由 `BOARD_RTK_BTUSB=true` 自动追加）。
- 加载与设备节点：`init.insmod.cfg` 加 `insmod /vendor/lib/modules/rtk_btusb.ko`；`ueventd.rockchip.rc` 加 `/dev/rtkbt_dev 0660 bluetooth net_bt`（`rtk_btusb` 使用私有 HCI 设备 `/dev/rtkbt_dev`，不创建 `/sys/class/bluetooth/hci0`，属正常）。
- 固件：`rtl8821c_fw`/`rtl8821c_config` 位于 `/vendor/etc/firmware/`；`rtkbt.mk` 另复制 `rtl_bt/rtl8821c_fw.bin`、`rtl_bt/rtl8821c_config.bin` 供主线 `btrtl` 备用（本机方案不依赖）。

## 4. 热插拔行为说明（对应用户问题：“拔了换另外一个又不识别”）

### 4.1 之前为什么换卡后不识别

旧固件（18:28 及以前）没有真正的换卡热插拔支持，原因有三层：

1. **只加载了启动时那张卡的驱动**：`wifi_load_driver()` 根据开机时检测到的芯片只 `insmod` 一个模块（例如开机插着 `0bda:8179` 时只加载 `8188eu.ko`）。拔掉后换 `0bda:c820`，`8821cu.ko` 从未加载，USB 设备虽然枚举成功，但没有驱动绑定，不会出现 `wlan0`。
2. **芯片类型被永久缓存**：`rk_wifi_ctrl.cpp` 的 `identify_sucess`/`recoginze_wifi_chip` 是进程级静态缓存，`wifi_load_driver()`、WiFi HAL 的 `get_wifi_hal_name()` 只在首次检测，之后即使换卡也继续返回旧芯片/默认 `APXXX`，所以开关 WiFi 也不会重新加载正确模块。
3. **Android 框架在网卡拔掉后自动关闭 WiFi**：实测 `wlan0` 被删除时 `wpa_supplicant` 退出、`wificond`/`WifiVendorHal` 停止，`WifiController` 因 “Recovery has been throttled” 把 WiFi 置为 disabled。即使新网卡的 `wlan0` 重新出现，系统不会自动重新打开 WiFi，需要手动开或外部触发 `svc wifi enable`。

### 4.2 现在的热插拔方案

1. **两个驱动同时预加载**：`init.insmod.cfg` 在开机时同时 `insmod 8188eu.ko` 与 `8821cu.ko`。两个模块各自只匹配自己 VID:PID 的 USB 接口，无符号冲突，实测可同时加载；这样无论先插哪张卡、后换哪张卡，内核 USB 核心都会自动绑定并创建 `wlan0`。
2. **守护服务 `wifi_hotplug.sh`**（已迁入 `device/rockchip/rk3399/rk3399_t/`，service 在 `device/rockchip/rk3399/init.rk3399.rc`，仅 `ro.product.device=rk3399_t` 时在 `sys.boot_completed=1` 启动；`seclabel u:r:wifi_hotplug:s0`，`sepolicy_vendor/wifi_hotplug.te` + `file_contexts` 专用 permissive 域）：
   - 每秒扫描 USB VID:PID，发现支持的网卡就确保对应模块已加载（若未加载则会自动 `insmod`）；
   - 通过 `settings get global wifi_on` 判断用户意图：`0` 表示用户手动关闭了 WiFi，此时不动作；`1`（网卡拔出/接口丢失时框架自动关闭不会改这个值）表示应保持 WiFi 开启；
   - 检测到 `wlan0` 就绪但 `cmd wifi status` 尚未同时出现 `Wifi is enabled` 与 `ClientModeManager` 时，自动执行 `svc wifi enable`，每 4 秒重试并持续重试直到真正恢复；若框架状态残留为“已开启但无 ClientModeManager”，先关闭再重新开启清理状态；
   - 这同时解决了 Android 在换卡后延迟执行的 `WifiController: Recovery has been throttled, disable wifi`（一次重试可能刚好被它打断，持续重试会立即恢复），并且用户手动关闭 WiFi 后换卡也不会被强行打开；
   - 支持无网卡开机后插入第一张 Realtek 网卡，以及 RTL8188EU ↔ RTL8821CU 换卡。
3. **去掉芯片检测永久缓存 + 无卡启动 Realtek fallback**：`rk_wifi_ctrl.cpp` 每次重新扫描；`ro.product.wifi.default=RTL8821CU` 保证无卡开机时 WiFi HAL 仍加载 Realtek HAL，之后热插拔不会继续使用 Broadcom HAL。
4. **蓝牙部分**：`rtk_btusb.ko` 也随 `init.insmod.cfg` 开机加载并注册 USB 驱动，RTL8821CU combo 卡插入时会自动绑定蓝牙接口；若开机时没有 combo 卡、之后插入，建议在系统设置里打开一次蓝牙（Android 蓝牙服务未实测无适配器启动后的自动恢复）。

### 4.3 已验证的热插拔场景

- 设备运行中，对 RTL8821CU 进行 USB 驱动 `unbind` 模拟拔出：`wlan0` 消失，Android 自动关闭 WiFi；
- 再 `bind` 模拟插入：`wlan0` 重建，守护服务 1 秒内检测到并自动 `svc wifi enable`，系统恢复 `Wifi is enabled`，`cmd wifi list-scan-results` 重新列出热点；
- 模拟换卡：`unbind` 后 `rmmod 8821cu`，守护服务检测到网卡 VID:PID 仍在但模块缺失，自动 `insmod 8821cu.ko`，驱动自动绑定、创建 `wlan0`，自动重新启用 WiFi 并扫描成功；
- 用户意图测试：网卡在位时执行 `svc wifi disable`（`wifi_on=0`），守护服务保持 WiFi 关闭、不强行打开；`svc wifi enable` 后恢复；模拟拔出网卡时 `wifi_on` 仍为 `1`，插回后守护服务自动恢复 `Wifi is enabled` + `ClientModeManager`，扫描成功；
- 实机物理插拔（测试过程中用户实际换卡）：设备上观察到 U 盘 → `0bda:c820` → `0bda:8179` → `0bda:c820` 多次物理切换，`8821cu` / `8188eu` 分别自动绑定、`wlan0` 重建，守护服务自动加载缺失模块并重新启用 WiFi；v3 版本针对换卡后 Android 延迟关闭 WiFi 的情况改为持续重试并已验证用户关闭 WiFi 的边界；
- 守护服务日志（`logcat -s wifi_hotplug`）示例：
  `detected RTL8821CU` → `loading 8821cu.ko` → `enabling wifi for RTL8821CU`；
- 两模块同时加载实测：`lsmod` 同时含 `8188eu 8821cu rtk_btusb`，无冲突。

> 说明：如果刚换卡后 1~2 秒内 `cmd wifi start-scan` 暂时没有结果，请等 `wlan0` 与 `ClientModeManager` 就绪（约 3~8 秒）后再扫；可用 `cmd wifi status` 和 `logcat -s wifi_hotplug` 查看状态。

## 5. 其它“已编入/存在但未逐一实机验证”的无线驱动

以下驱动存在于内核或 `/vendor/lib/modules/`，但本次准出**未对具体硬件逐一验证**，仅作为兼容性储备：

- 内核内置 USB WiFi：
  - Realtek：`rtl8187`、`rtl8xxxu`（含 `RTL8XXXU_UNTESTED`；理论覆盖部分 RTL8188EU/8192CU/8723AU/8821AU）
  - MediaTek/Ralink：`rt2x00`（`rt2500usb`、`rt73usb`、`rt2800usb`）、`mt7601u`
  - Atheros：`ath9k_htc`、`carl9170`、`ar5523`
- Rockchip SDK 预置模块（`/vendor/lib/modules/`）：`8723cs.ko`、`8822cs.ko`、`8822es.ko`、`8852be.ko`、`aic8800_bsp/fdrv/btlpm.ko`、`rtkm.ko`、`bcmdhd.ko` 等。
- 以上未做硬件验证的驱动，不能等同于“已验证支持”；如需支持其它型号 USB 网卡，请提供 VID:PID 与型号再做针对性适配。

## 6. 常用验证命令（adb root）

```bash
# 当前网卡 / 驱动 / 接口
for d in /sys/bus/usb/devices/*; do
  [ -f $d/idVendor ] && echo "$d $(cat $d/idVendor):$(cat $d/idProduct) $(cat $d/product 2>/dev/null)"
done
cat /proc/modules | grep -E '8188|8821|rtk_btusb'
ls -l /sys/bus/usb/drivers/rtl8188eu /sys/bus/usb/drivers/rtl8821cu /sys/bus/usb/drivers/rtk_btusb
ip link | grep wlan
cmd wifi status
cmd wifi start-scan; sleep 5; cmd wifi list-scan-results

# 热插拔守护日志
logcat -d -s wifi_hotplug | tail -30

# 蓝牙（combo 卡）
dumpsys bluetooth_manager | grep -E 'enabled:|state:'
```


## 7. 版本/位置说明（最终版 2026-12-20 21:28）

- `wifi_hotplug.sh` 已从 `device/rockchip/common/rootdir/` 移至 `device/rockchip/rk3399/rk3399_t/`；`init.rockchip.rc`、`rootdir.mk` 已撤销相关公共改动。
- service 定义位于 `device/rockchip/rk3399/init.rk3399.rc`，`seclabel u:r:wifi_hotplug:s0`，启动条件 `sys.boot_completed=1 && ro.product.device=rk3399_t`。
- SELinux：新增 `device/rockchip/rk3399/sepolicy_vendor/wifi_hotplug.te`（`type wifi_hotplug, domain;`、`type wifi_hotplug_exec, exec_type, vendor_file_type, file_type;`、`permissive wifi_hotplug;`、`init_daemon_domain(wifi_hotplug)`），`file_contexts` 增加 `/vendor/bin/wifi_hotplug\.sh u:object_r:wifi_hotplug_exec:s0`。
- 最终整包 `super.img` MD5 `6fc8265c5ea14107df62d4a2e0179cdd`，模块与 `wifi_hotplug.sh` 校验见 `docs/08-版本与固件校验.md`。
- 当前设备为 overlay 测试环境（`wifi_hotplug` 临时以 `u:r:autosync:s0` 运行），最终 `u:r:wifi_hotplug:s0` 标签需刷入 21:28 整包并清除 `/mnt/scratch` overlay 后复核。
