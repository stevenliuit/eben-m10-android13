#
# Copyright 2014 The Android Open-Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#

# First lunching is T, api_level is 33
PRODUCT_SHIPPING_API_LEVEL := 33
PRODUCT_DTBO_TEMPLATE := $(LOCAL_PATH)/dt-overlay.in
PRODUCT_BOOT_DEVICE := fe330000.sdhci
include device/rockchip/common/build/rockchip/DynamicPartitions.mk
include device/rockchip/rk3399/rk3399_t/BoardConfig.mk
include device/rockchip/common/BoardConfig.mk
$(call inherit-product, $(SRC_TARGET_DIR)/product/full_base.mk)
# Inherit from those products. Most specific first.
$(call inherit-product, device/rockchip/rk3399/device.mk)
$(call inherit-product, device/rockchip/common/device.mk)

PRODUCT_CHARACTERISTICS := tablet

PRODUCT_NAME := rk3399_t
PRODUCT_DEVICE := rk3399_t
PRODUCT_BRAND := rockchip
PRODUCT_MODEL := rk3399_t
PRODUCT_MANUFACTURER := rockchip
PRODUCT_AAPT_PREF_CONFIG := hdpi

PRODUCT_PACKAGES += \
    SoundRecorder

PRODUCT_PACKAGE_OVERLAYS += device/rockchip/rk3399/rk3399_t/overlay
# Get the long list of APNs
PRODUCT_COPY_FILES += vendor/rockchip/common/phone/etc/apns-full-conf.xml:system/etc/apns-conf.xml
PRODUCT_COPY_FILES += vendor/rockchip/common/phone/etc/spn-conf.xml:system/etc/spn-conf.xml
PRODUCT_PROPERTY_OVERRIDES += \
    ro.product.version = 1.0.0 \
    ro.product.ota.host = 192.168.1.1:8888 \
    ro.sf.lcd_density=320

# Touch mapping.  The vendor InputFlinger patch in
# frameworks/native/services/inputflinger/reader/mapper/TouchInputMapper.cpp
# (getporpSystemRotate()) reads ro.surface_flinger.primary_display_orientation
# and DEFAULTS TO ORIENTATION_270 when the property is missing, which rotates
# every touch event by 270 degrees.  All rk3399 boards in this SDK declare
# SF_PRIMARY_DISPLAY_ORIENTATION := 0, so the touch orientation must be 0 too.
PRODUCT_PROPERTY_OVERRIDES += ro.surface_flinger.primary_display_orientation=ORIENTATION_0

# 1r1b-m10: Rockchip AIDL vibrator HAL (writes /sys/class/timed_output/vibrator/enable).
# Safe for boards without the node: the HAL reports no vibrator then.
PRODUCT_PACKAGES += android.hardware.vibrator-service.rockchip

# 1r1b-m10: device/rockchip/common/device.mk adds
# device/rockchip/common/overlay_screenoff (DEVICE_PACKAGE_OVERLAYS) which forces
# the screen timeout default to 0x7fffffff ("never").  Drop it for this product and
# use our own SettingsProvider defaults (2 min timeout, 70% brightness).
DEVICE_PACKAGE_OVERLAYS := device/rockchip/rk3399/rk3399_t/overlay_device $(filter-out %/overlay_screenoff,$(DEVICE_PACKAGE_OVERLAYS))

# 1r1b-m10: Default system language Simplified Chinese and China time zone.
# The first entry of PRODUCT_LOCALES is exported as ro.product.locale by
# build/make/core/sysprop.mk, which AndroidRuntime/framework uses as the
# factory default before persist.sys.locale exists.  The persist properties
# in vendor/build.prop seed timezone/locale on a fresh data partition;
# later user changes are stored under /data/property and override them.
PRODUCT_LOCALES := zh_CN en_US
PRODUCT_PROPERTY_OVERRIDES += \
    persist.sys.locale=zh-CN \
    persist.sys.timezone=Asia/Shanghai \
    ro.product.default_timezone=Asia/Shanghai \
    ro.product.wifi.default=RTL8821CU

# 1r1b-m10: USB WiFi adapter hotplug / auto re-enable helper
PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/wifi_hotplug.sh:$(TARGET_COPY_OUT_VENDOR)/bin/wifi_hotplug.sh
