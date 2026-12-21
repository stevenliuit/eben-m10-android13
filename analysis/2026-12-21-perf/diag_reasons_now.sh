#!/system/bin/sh
setprop vendor.hwc.log 0
sleep 1
input keyevent 224; sleep 0.5; input keyevent 3; sleep 3
logcat -c
setprop vendor.hwc.log 2
sleep 3
echo "=== idle comp"
dumpsys SurfaceFlinger | grep -E 'usesDeviceComposition|usesClientComposition'
echo "=== idle fallback reasons (3s)"
logcat -d | grep 'go to GPU GLES' | sed 's/.*hwcomposer-drm: //' | sed 's/[0-9][0-9.]*/N/g' | sort | uniq -c | sort -rn | head -12
echo "=== idle rga/rot logs count"
logcat -d | grep -cE 'RK_RGA_PREPARE_ASYNC|ApplyPreRotate|rgaRotateScale'
logcat -d | grep -E 'RK_RGA_PREPARE_ASYNC|ApplyPreRotate|rgaRotateScale|HWC: isSupportRkRga' | head -8
logcat -c
input swipe 1400 768 500 768 500
sleep 0.4
echo "=== mid swipe comp"
dumpsys SurfaceFlinger | grep -E 'usesDeviceComposition|usesClientComposition'
sleep 0.6
echo "=== swipe fallback reasons"
logcat -d | grep 'go to GPU GLES' | sed 's/.*hwcomposer-drm: //' | sed 's/[0-9][0-9.]*/N/g' | sort | uniq -c | sort -rn | head -12
echo "=== swipe rga logs"
logcat -d | grep -E 'RK_RGA_PREPARE_ASYNC|ApplyPreRotate|rgaRotateScale|Failed to prepare rga|flush rga' | head -12
echo "=== swipe rga count"
logcat -d | grep -cE 'RK_RGA_PREPARE_ASYNC'
echo "=== swipe layer table"
dumpsys SurfaceFlinger | sed -n '/HWC layers:/,/^$/p' | head -40
sleep 3
echo "=== settled comp"
dumpsys SurfaceFlinger | grep -E 'usesDeviceComposition|usesClientComposition'
setprop vendor.hwc.log 0
