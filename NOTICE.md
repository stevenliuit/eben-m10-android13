# NOTICE / 许可说明

本仓库是 E人E本 M10（`1r1b-m10` / RK3399）Android 13 移植准出资料包，包含：

- **Linux 内核（5.10）与 U-Boot 修改/补丁**：遵循 GPL-2.0（及相关内核/U-Boot 许可）。
- **Realtek 无线/蓝牙驱动源码**（`source/external-modules/rtl8188eu`、`rtl8821cu`、`rtk_btusb`）：来源于 Realtek 公开驱动及 morrownr 社区更新，版权归 Realtek Semiconductor Corp. 及相应贡献者，遵循其源文件中的 GPL/Realtek 许可条款。
- **Android / Rockchip SDK 修改补丁**：遵循 Apache-2.0 及原项目许可；Android 框架/HAL 代码版权归 AOSP/Rockchip 等原权利人所有。
- **文档与整理内容**：由本项目整理，供设备维护/移植参考；第三方商标（E人E本、Realtek、Rockchip、Android 等）归各自权利人所有。

本仓库**不包含**完整 Android 固件镜像（`update_final_1r1b-m10.img`，约 1.7GB，含第三方专有组件），仅提供校验值、分区模块/loader 与构建说明。完整固件的分发/使用请遵守原厂及第三方组件许可；刷机风险由操作者自行承担。

`source/modified-files/`、`source/added-files/`、`configs/`、`dts/` 中的内容仅用于记录和复现本次 `1r1b-m10` 准出版本；对共享路径的修改说明见 `docs/02-修改总览.md` 第 7 节。
