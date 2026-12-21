#!/system/bin/sh
# Repeated interleaved A/B: policy 6 (device comp) vs policy 0 (GPU comp), hwc log off.
setprop vendor.hwc.log 0
getprop vendor.hwc.log
input keyevent 224; sleep 0.5; input keyevent 3; sleep 4
run_trial() {
  tag="$1"; pol="$2"
  setprop vendor.hwc.compose_policy "$pol"
  input keyevent 224; sleep 0.3; input keyevent 3; sleep 3
  dumpsys gfxinfo com.android.launcher3 reset >/dev/null 2>&1
  ( sleep 0.5; top -b -n 1 -m 6 -o %CPU,PID,NAME 2>/dev/null | sed -n '5,12p' > /data/local/tmp/top_$tag.txt ) &
  input swipe 1400 768 400 768 1500
  input swipe 400 768 1400 768 1500
  input swipe 1400 768 400 768 1500
  input swipe 400 768 1400 768 1500
  wait
  sleep 1
  comp=$(dumpsys SurfaceFlinger | grep -E 'usesDeviceComposition|usesClientComposition' | tr '\n' ' ')
  info=$(dumpsys gfxinfo com.android.launcher3 | grep -E 'Total frames rendered|Janky frames:|50th percentile|90th percentile|Number Slow UI thread|Number Slow issue draw commands|50th gpu' | tr '\n' '|')
  echo "$tag pol=$pol comp=[$comp] $info"
  echo "  top: $(tr '\n' ';' < /data/local/tmp/top_$tag.txt)"
}
run_trial A1 6
run_trial B1 0
run_trial A2 6
run_trial B2 0
run_trial A3 6
run_trial B3 0
setprop vendor.hwc.compose_policy 6
