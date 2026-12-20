#!/vendor/bin/sh
# 1r1b-m10 USB WiFi hotplug helper.
# Loads the driver matching the currently attached Realtek USB NIC and
# re-enables WiFi after an adapter is (re)inserted when the system WiFi
# setting (global wifi_on) is enabled. User-initiated WiFi off is respected.
PATH=/vendor/bin:/system/bin:/system/xbin:/sbin:/bin

MODDIR=/vendor/lib/modules
TAG=wifi_hotplug

log_msg() {
    log -t "$TAG" "$*" 2>/dev/null
}

detect_chip() {
    for d in /sys/bus/usb/devices/*; do
        [ -f "$d/idVendor" ] || continue
        vid=$(cat "$d/idVendor" 2>/dev/null)
        pid=$(cat "$d/idProduct" 2>/dev/null)
        case "$vid:$pid" in
            0bda:8179|0bda:0179)
                echo RTL8188EU
                return 0
                ;;
            0bda:c820|0bda:c821|0bda:c82a|0bda:c82b|0bda:b820|0bda:b82b)
                echo RTL8821CU
                return 0
                ;;
        esac
    done
    return 1
}

load_driver() {
    case "$1" in
        RTL8188EU) mod=8188eu; ko=8188eu.ko ;;
        RTL8821CU) mod=8821cu; ko=8821cu.ko ;;
        *) return 1 ;;
    esac
    if ! grep -q "^$mod " /proc/modules 2>/dev/null; then
        if [ -f "$MODDIR/$ko" ]; then
            log_msg "loading $ko"
            insmod "$MODDIR/$ko"
        fi
    fi
}

log_msg "service started"
last_chip=""
cycle=0
next_try=0
last_log=0

while true; do
    cycle=$((cycle + 1))
    chip=$(detect_chip)
    if [ -n "$chip" ]; then
        if [ "$chip" != "$last_chip" ]; then
            log_msg "detected $chip"
            last_chip="$chip"
            next_try=0
            last_log=0
        fi
        load_driver "$chip"
        if [ -e /sys/class/net/wlan0 ]; then
            # global wifi_on is 0 only after a user/framework toggle off;
            # a driver/interface loss disables the stack but leaves wifi_on=1.
            wifi_on=$(settings get global wifi_on 2>/dev/null)
            if [ "$wifi_on" != "0" ]; then
                status=$(cmd wifi status 2>/dev/null)
                case "$status" in
                    *"Wifi is enabled"*"ClientModeManager"*|*"ClientModeManager"*"Wifi is enabled"*)
                        next_try=0
                        last_log=0
                        ;;
                    *)
                        if [ "$cycle" -ge "$next_try" ]; then
                            if [ "$last_log" = "0" ] || [ $((cycle - last_log)) -ge 30 ]; then
                                log_msg "enabling wifi for $chip"
                                last_log=$cycle
                            fi
                            case "$status" in
                                *"Wifi is enabled"*)
                                    svc wifi disable
                                    sleep 1
                                    ;;
                            esac
                            svc wifi enable
                            next_try=$((cycle + 4))
                        fi
                        ;;
                esac
            fi
        fi
    else
        if [ -n "$last_chip" ]; then
            log_msg "removed $last_chip"
            last_chip=""
            next_try=0
            last_log=0
        fi
    fi
    sleep 1
done
