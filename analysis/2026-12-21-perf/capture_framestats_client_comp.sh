#!/system/bin/sh
setprop vendor.hwc.compose_policy 0
input keyevent 224; sleep 0.5; input keyevent 3; sleep 4
dumpsys gfxinfo com.android.launcher3 reset >/dev/null
input swipe 1400 768 400 768 1200
input swipe 400 768 1400 768 1200
sleep 1
dumpsys SurfaceFlinger | grep -E 'usesDeviceComposition|usesClientComposition'
dumpsys gfxinfo com.android.launcher3 framestats > /data/local/tmp/framestats_p0.txt
dumpsys gfxinfo com.android.launcher3 > /data/local/tmp/gfxinfo_p0.txt
setprop vendor.hwc.compose_policy 6
wc -l /data/local/tmp/framestats_p0.txt /data/local/tmp/gfxinfo_p0.txt
