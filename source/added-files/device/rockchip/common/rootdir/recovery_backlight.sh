#!/system/bin/sh
# Keep the panel backlight off during the boot/recovery display handover
# (pwm_bl.quiescent=1) so DSI re-init glitches are not visible, then turn
# the backlight on once recovery UI has initialized DRM and drawn its menu.
sleep 1
cmdline=
read cmdline < /proc/cmdline
case "$cmdline" in
  *pwm_bl.quiescent=1*)
    echo 178 > /sys/class/backlight/backlight/brightness
    ;;
esac
