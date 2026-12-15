# Sourced by the installer after the user selects the peripheral update.
[ -b "$NSYS" ] || die "internal GBOSSYS partition not found"
case "$(readlink -f "/sys/class/block/${NSYS##*/}")" in
  */nvme/*) ;;
  *) die "target is not an internal NVMe partition";;
esac
mkdir -p /mnt/nsys
mount -t vfat -o noatime "$NSYS" /mnt/nsys || die "cannot mount installed GBOSSYS"
installed=/mnt/nsys/gbos
[ -s "$installed/gbos.cfg" ] && [ -d "$installed/logs" ] || die "gbOS86 installation files missing"
say "Saving the latest internal boot log to the USB..."
save_logs "$installed" 1
say "Updating Wi-Fi and Mac power settings..."
cfg="$installed/gbos.cfg"
next="$cfg.wifi-new"
awk '
  /^MODOPTS="[^"]*"$/ {
    n = split(substr($0, 10, length($0) - 10), options, /[[:space:]]+/)
    printf "MODOPTS=\""
    for (i = 1; i <= n; i++)
      if (options[i] != "" && options[i] !~ /^brcmfmac[.]feature_disable=/)
        printf "%s ", options[i]
    print "brcmfmac.feature_disable=0x82000\""
    found++
    next
  }
  /^(POWER_BUTTON|SLEEP_DIAG|MAC_T2_SLEEP)=/ { next }
  {print}
  END {
    if (found != 1) exit 1
    print "POWER_BUTTON=sleep"
    print "SLEEP_DIAG=1"
    print "MAC_T2_SLEEP=1"
  }
' "$cfg" >"$next" || die "could not safely edit MODOPTS"
sh -n "$next" || die "updated configuration failed syntax validation"
grep -q 'brcmfmac.feature_disable=0x82000' "$next" || die "Wi-Fi option missing"
[ -e "$cfg.before-wifi-auth" ] || cp "$cfg" "$cfg.before-wifi-auth" || die "cannot save old configuration"
glow_src="$G/kmod/glowbar/start.sh"
glow_dst="$installed/kmod/glowbar/start.sh"
[ -s "$glow_src" ] && [ -s "$glow_dst" ] || die "Touch Bar files missing"
sh -n "$glow_src" || die "invalid Touch Bar startup script"
cp "$glow_src" "$glow_dst.new" || die "cannot stage Touch Bar fix"
cmp -s "$glow_src" "$glow_dst.new" || die "Touch Bar copy verification failed"
[ -e "$glow_dst.before-usb-reset" ] || cp "$glow_dst" "$glow_dst.before-usb-reset" || die "cannot save old Touch Bar script"
mv -f "$glow_dst.new" "$glow_dst" || die "cannot activate Touch Bar fix"
cmp -s "$glow_src" "$glow_dst" || die "Touch Bar install verification failed"
mkdir -p "$installed/kmod/mac-battery" "$installed/kmod/trackpad" || die "cannot create battery driver directory"
for file in hook.sh hwdetect.sh kmod/glowbar/touchbar-glow kmod/trackpad/t2-trackpad-scroll kmod/mac-battery/sbshc.ko kmod/mac-battery/sbs.ko; do
    source="$G/$file"
    destination="$installed/$file"
    [ -s "$source" ] || die "missing update file $file"
    cp "$source" "$destination.new" || die "cannot stage $file"
    cmp -s "$source" "$destination.new" || die "cannot verify $file"
done
for file in kmod/mac-battery/sbshc.ko kmod/mac-battery/sbs.ko kmod/glowbar/touchbar-glow kmod/trackpad/t2-trackpad-scroll hwdetect.sh hook.sh; do
    mv -f "$installed/$file.new" "$installed/$file" || die "cannot activate $file"
done
mv -f "$next" "$cfg" || die "cannot activate configuration"
sync
umount /mnt/nsys || die "could not unmount internal system volume"
say "Quick peripherals update done. Remove the USB stick after shutdown."
ask "Press Enter to power off. "
fat_off poweroff
