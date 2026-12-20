#!/bin/bash
# Full firmware build for 1r1b-m10 (E人E本 M10), Android 13 / RK3399 / kernel 5.10.
# Builds kernel Image + DTB + resource/boot/recovery + Android (-A) + update image (-u)
# and publishes the result as /home/steven/update_final_1r1b-m10.img.
ROOT=/home/steven/rk-board-dev/android13/rk-android13
cd "$ROOT" || exit 1
K=kernel-5.10
export PATH=$PWD/prebuilts/clang/host/linux-x86/clang-r450784d/bin:$PATH
TC="ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- LLVM=1 LLVM_IAS=1"

echo "== [1/6] kernel Image $(date)"
( cd $K && make $TC Image -j16 ) || { echo "FAILED kernel Image"; exit 1; }

echo "== [2/6] DTB $(date)"
( cd $K && rm -f arch/arm64/boot/dts/rockchip/rk3399/1r1b-m10.dtb && \
  make $TC rockchip/rk3399/1r1b-m10.dtb -j16 ) || { echo "FAILED dtb"; exit 1; }

echo "== [3/6] mkimg + pack_resource $(date)"
( cd $K && bash scripts/mkimg --dtb rk3399/1r1b-m10.dtb ) || { echo "FAILED mkimg"; exit 1; }
cp -f $K/arch/arm64/boot/Image out/target/product/rk3399_t/kernel
( cd u-boot && ./scripts/pack_resource.sh ../$K/resource.img >/dev/null && \
  cp resource.img ../$K/resource.img ) || { echo "FAILED pack_resource"; exit 1; }

echo "== [3.5/6] build rtl8821cu wifi module $(date)"
( cd external/wifi_driver/rtl8821cu && make $TC -C ../../../kernel-5.10 M=$PWD modules -j16 ) || { echo "FAILED rtl8821cu"; exit 1; }
( cd external/wifi_driver/rtl8188eu && touch os_dep/linux/ioctl_cfg80211.c && make $TC -C ../../../kernel-5.10 M=$PWD CONFIG_RTL8188EU=m modules -j16 ) || { echo "FAILED rtl8188eu"; exit 1; }

echo "== [3.6/6] build rtk_btusb bt module $(date)"
( cd external/rtk_btusb && touch rtk_btusb.c && make $TC -C ../../kernel-5.10 M=$PWD modules -j16 ) || { echo "FAILED rtk_btusb"; exit 1; }

echo "== [4/6] Android build (-A) $(date)"
source build/envsetup.sh >/dev/null 2>&1
lunch rk3399_t-userdebug >/dev/null 2>&1
rm -f out/target/product/rk3399_t/boot.img out/target/product/rk3399_t/recovery.img
./build.sh -A || { echo "FAILED build.sh -A"; exit 1; }

echo "== [5/6] update image (-u) $(date)"
./build.sh -u || { echo "FAILED build.sh -u"; exit 1; }

echo "== [6/6] publish $(date)"
IMG=$(ls -t rockdev/Image-rk3399_t/update-1r1b-m10-android13-lcd-*.img | head -1)
[ -f "$IMG" ] || { echo "FAILED: no update image"; exit 1; }
cp -f "$IMG" /home/steven/update_final_1r1b-m10.img
ls -l /home/steven/update_final_1r1b-m10.img
md5sum "$IMG" /home/steven/update_final_1r1b-m10.img
md5sum rockdev/Image-rk3399_t/boot.img rockdev/Image-rk3399_t/resource.img \
       rockdev/Image-rk3399_t/uboot.img rockdev/Image-rk3399_t/super.img
echo "== done $(date)"
