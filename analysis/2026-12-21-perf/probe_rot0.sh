#!/system/bin/sh
setprop vendor.hwc.log 0
wm user-rotation lock 0
sleep 3
input keyevent 224; sleep 0.5; input keyevent 3; sleep 3
echo "=== rot0: user_rotation=$(settings get system user_rotation) size=$(wm size | tr '\n' ' ')"
echo "=== rot0 layers"
dumpsys SurfaceFlinger | sed -n '/HWC layers:/,/^$/p' | head -40
echo "=== rot0 comp"
dumpsys SurfaceFlinger | grep -E 'usesDeviceComposition|usesClientComposition'
logcat -c
setprop vendor.hwc.log 2
sleep 2
echo "=== rot0 active fallback reasons"
logcat -d | grep 'go to GPU GLES' | sed 's/.*hwcomposer-drm: //' | sed 's/[0-9][0-9.]*/N/g' | sort | uniq -c | sort -rn | head -12
echo "=== rot0 active comp"
dumpsys SurfaceFlinger | grep -E 'usesDeviceComposition|usesClientComposition'
echo "=== rot0 rga logs"
logcat -d | grep -E 'RK_RGA_PREPARE_ASYNC|ApplyPreRotate|rgaRotateScale|too many rotate' | head -6
echo "=== rot0 swipe"
logcat -c
input swipe 768 1500 768 500 600
sleep 0.3
dumpsys SurfaceFlinger | grep -E 'usesDeviceComposition|usesClientComposition'
sleep 0.4
echo "=== rot0 swipe fallback"
logcat -d | grep 'go to GPU GLES' | sed 's/.*hwcomposer-drm: //' | sed 's/[0-9][0-9.]*/N/g' | sort | uniq -c | sort -rn | head -12
echo "=== rot0 swipe rga"
logcat -d | grep -E 'RK_RGA_PREPARE_ASYNC|ApplyPreRotate|rgaRotateScale' | head -8
echo "=== rot0 swipe layer table"
dumpsys SurfaceFlinger | sed -n '/HWC layers:/,/^$/p' | head -30
setprop vendor.hwc.log 0
wm user-rotation lock 1
sleep 2
echo "=== restored rotation=$(settings get system user_rotation)"
