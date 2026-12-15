#!/system/bin/sh
set -eu

base=/postinstall/gbos/kmod/glowbar
log=/postinstall/gbos/logs/boot-$1/glowbar.txt
exec >>"$log" 2>&1

for vendor in /sys/bus/usb/devices/*/idVendor; do
    [ -r "$vendor" ] || continue
    device=${vendor%/*}
    if [ "$(cat "$vendor")" = 05ac ] && [ "$(cat "$device/idProduct")" = 8302 ]; then
        found=1
        break
    fi
done
if [ "${found:-0}" != 1 ]; then
    echo 'Glowbar: no supported Touch Bar found'
    exit 0
fi

if [ ! -d /sys/module/hid_appletb_bl ]; then
    insmod "$base/hid-appletb-bl.ko" || echo 'Glowbar: backlight driver unavailable'
fi
configuration="$device/bConfigurationValue"
if [ ! -d /sys/module/appletbdrm ]; then
    echo 'Glowbar: resetting the Touch Bar USB configuration before display probe'
    printf '0\n' >"$configuration"
    sleep 1
    printf '2\n' >"$configuration"
    sleep 3
    echo "Glowbar: USB configuration $(cat "$configuration"); loading display driver"
    insmod "$base/appletbdrm.ko"
fi
# Detach only the Touch Bar's HID interface; the display driver uses a different USB interface.
for interface in "$device":*; do
    [ -r "$interface/bInterfaceClass" ] || continue
    [ "$(cat "$interface/bInterfaceClass")" = 03 ] || continue
    [ "$(basename "$(readlink "$interface/driver" 2>/dev/null || printf none)")" = usbhid ] || continue
    printf '%s\n' "${interface##*/}" >/sys/bus/usb/drivers/usbhid/unbind \
      && echo 'Glowbar: Touch Bar pointer input detached' || echo 'Glowbar: could not detach pointer input'
done
for backlight in /sys/class/backlight/appletb*; do
    [ -w "$backlight/brightness" ] || continue
    maximum=$(cat "$backlight/max_brightness")
    echo "$(( (maximum + 2) / 3 ))" >"$backlight/brightness"
done
umask 077
state_dir=$(mktemp -d /dev/gbos-glowbar.XXXXXX)
state="$state_dir/state"
/system/bin/sh "$base/watch.sh" "$state" &
watcher=$!
trap 'kill "$watcher" 2>/dev/null || true; rm -rf "$state_dir"' EXIT
"$base/touchbar-glow" "$state"
