#!/system/bin/sh
# Bind test HWC with non-YUV RGA pre-rotation support.
for i in 1 2 3 4 5 6 7 8; do umount -l /vendor/lib64/hw/hwcomposer.rk30board.so 2>/dev/null; done
chcon u:object_r:vendor_file:s0 /data/local/tmp/hwc_new4.so
mount --bind /data/local/tmp/hwc_new4.so /vendor/lib64/hw/hwcomposer.rk30board.so; echo "hwc bind rc=$?"
ls -lZ /vendor/lib64/hw/hwcomposer.rk30board.so /vendor/lib64/librga.so
md5sum /vendor/lib64/hw/hwcomposer.rk30board.so /vendor/lib64/librga.so
logcat -c
setprop vendor.hwc.log 2
setprop ctl.restart vendor.hwcomposer-2-1
sleep 35
input keyevent 224
sleep 1
input keyevent 3
sleep 8
pid=$(pidof android.hardware.graphics.composer@2.1-service)
echo "=== composer pid=$pid status=$(getprop init.svc.vendor.hwcomposer-2-1)"
echo "=== module logs"
logcat -d -b all | grep -E 'HWC: isSupportRkRga|falling back to gralloc|load: module|rga_api version|Failed to prepare rga|rgaRotateScale error|RGA Allocate|Rotation is not supported' | head -15
echo "=== maps"
grep -E 'hwcomposer.rk30board|librga|libGLES' /proc/$pid/maps 2>/dev/null | awk '{print $6}' | sort -u | head -10
echo "=== fd rga"
ls -l /proc/$pid/fd 2>/dev/null | grep -i rga
echo "=== composition idle home"
dumpsys SurfaceFlinger | grep -E 'usesDeviceComposition|usesClientComposition'
dumpsys SurfaceFlinger | sed -n '/HWC layers:/,/Planner/p' | head -32
echo "=== GPU fallback reasons"
logcat -d | grep -E 'go to GPU GLES' | sed 's/.*hwcomposer-drm: //' | sed 's/[0-9][0-9.]*/N/g' | sort | uniq -c | sort -rn | head -12
echo "=== RGA rotate debug samples"
logcat -d | grep -E 'RGA_PREPARE_ASYNC|RGA Allocate|RGA free' | head -8
echo "=== recent errors"
logcat -d -b all | grep -E 'hwcomposer-drm.*(E |error|failed|Failed|invalid)|rockchiprga.*(E |error|fail)' | tail -15
screencap -p /data/local/tmp/after_rot_home.png
setprop vendor.hwc.log 0
