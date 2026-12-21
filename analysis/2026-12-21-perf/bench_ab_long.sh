#!/system/bin/sh
echo "anim scales: $(settings get global window_animation_scale) $(settings get global transition_animation_scale) $(settings get global animator_duration_scale)"
echo "rotation: $(settings get system user_rotation)"
run_ab() {
  tag="$1"; pol="$2"
  setprop vendor.hwc.compose_policy "$pol"
  input keyevent 224; sleep 1; input keyevent 3; sleep 4
  dumpsys gfxinfo com.android.launcher3 reset >/dev/null 2>&1
  ( sleep 1; dumpsys SurfaceFlinger | grep -E 'usesDeviceComposition|usesClientComposition' | tr '\n' ' ' > /data/local/tmp/comp_mid_$tag.txt ) &
  input swipe 1400 768 400 768 1800
  input swipe 400 768 1400 768 1800
  input swipe 1400 768 400 768 1800
  input swipe 400 768 1400 768 1800
  sleep 2
  comp=$(dumpsys SurfaceFlinger | grep -E 'usesDeviceComposition|usesClientComposition' | tr '\n' ' ')
  mid=$(cat /data/local/tmp/comp_mid_$tag.txt 2>/dev/null)
  info=$(dumpsys gfxinfo com.android.launcher3 | grep -E 'Total frames rendered|Janky frames:|50th percentile|90th percentile|95th percentile|Number Slow UI thread|Number Slow issue draw commands' | tr '\n' '|')
  echo "$tag pol=$pol mid=[$mid] end=[$comp] $info"
}
run_ab A1 6
run_ab B1 0
run_ab A2 6
run_ab B2 0
setprop vendor.hwc.compose_policy 6
