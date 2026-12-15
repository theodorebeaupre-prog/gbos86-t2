#!/usr/bin/env bash
set -euo pipefail

usage() {
    cat <<'HELP'
Usage: ./build-iso.sh PAYLOAD_DIR T2_BOOT.EFI OUTPUT.iso

PAYLOAD_DIR is a clean gbos/ directory from a prepared T2 installer.
It must contain super.img, super.layout, gbos.cfg, the installer scripts,
and the modules and firmware that match the supplied T2 EFI loader.
The script builds the updated trackpad and Glowbar, then packages a
UEFI ISO with a writable GBOS partition for use as a raw USB image.
HELP
}

fail() { printf 'build-iso: %s\n' "$*" >&2; exit 1; }
if [[ ${1:-} == --help ]]; then usage; exit 0; fi
if [[ $# != 3 ]]; then usage >&2; exit 2; fi
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
payload=$(cd -- "$1" && pwd) || fail "payload directory missing"
loader=$2
output_dir=$(cd -- "$(dirname -- "$3")" && pwd) || fail "output directory missing"
output="$output_dir/$(basename -- "$3")"
[[ $output == *.iso ]] || fail "output must end in .iso"
[[ ! -e $output && ! -L $output ]] || fail "output already exists: $output"
[[ -f $loader && -s $loader ]] || fail "T2 EFI loader missing"
[[ $(uname -m) == x86_64 && $(uname -s) == Linux ]] || fail "build on x86-64 Linux"

for tool in cc pkg-config mkfs.fat mmd mcopy xorriso truncate objdump du; do
    command -v "$tool" >/dev/null || fail "missing dependency: $tool"
done
objdump -f "$loader" | awk '/file format pei-x86-64/ {ok=1} END {exit !ok}' ||
    fail "loader must be an x86-64 EFI executable"
for file in super.img super.layout gbos.cfg install.sh hook.sh hwdetect.sh; do
    [[ -s "$payload/$file" ]] || fail "payload missing $file"
done
[[ -d "$payload/modules/lib/modules" ]] || fail "payload missing kernel modules"
[[ $(stat -c %s "$payload/super.img") -lt 4294967296 ]] || fail "super.img exceeds FAT32 file size limit"

scratch=$(mktemp -d)
partial=$(mktemp -- "$output_dir/.gbos-iso.XXXXXX")
trap 'rm -rf -- "$scratch"; rm -f -- "$partial"' EXIT
mkdir -p "$scratch"/{tree,stage/gbos}
stage="$scratch/stage/gbos"

# Skip logs and host filesystem metadata from previously booted media.
shopt -s dotglob nullglob
for item in "$payload"/*; do
    case ${item##*/} in logs|pstore*|.*|*.log|*.before-*|*.new) continue ;; esac
    cp -R -- "$item" "$stage/"
done
find "$stage" -type f \( -name '._*' -o -name '.DS_Store' -o -name '*.log' \) -delete
[[ -z $(find "$stage" -type l -print -quit) ]] || fail "payload contains symbolic links"
mkdir -p "$stage"/{mac-t2-installer,kmod/trackpad,kmod/glowbar}
cp -- "$loader" "$stage/mac-t2-installer/BOOTX64.EFI"
cp -- "$root/installer/quick-update.sh" "$stage/mac-t2-installer/"
cp -- "$root/glowbar/"{start.sh,watch.sh} "$stage/kmod/glowbar/"
grep -q 'mac-t2-installer/quick-update.sh' "$stage/install.sh" ||
    fail "apply installer/install.sh.patch to the payload first"
grep -q 'service gbos_t2_trackpad_scroll' "$stage/hook.sh" ||
    fail "apply installer/hook.sh.patch to the payload first"
sed -i '/^MODE=/d' "$stage/gbos.cfg"
printf '\nMODE=install\n' >>"$stage/gbos.cfg"

cc -O2 -Wall -Wextra -static "$root/trackpad/scroll.c" -o "$stage/kmod/trackpad/t2-trackpad-scroll"
# pkg-config emits compiler arguments as separate shell words.
read -r -a drm_flags <<< "$(pkg-config --cflags libdrm)"
read -r -a drm_libs <<< "$(pkg-config --static --libs libdrm)"
cc -O2 -static "${drm_flags[@]}" "$root/glowbar/glowbar.c" "${drm_libs[@]}" -o "$stage/kmod/glowbar/touchbar-glow"

printf 'Building FAT32 partitions...\n'
efi="$scratch/efi.img"
data="$scratch/data.img"
truncate -s 128M "$efi"
mkfs.fat -F 32 -n GBOS_EFI "$efi" >/dev/null
mmd -i "$efi" ::/EFI ::/EFI/BOOT
mcopy -i "$efi" "$loader" ::/EFI/BOOT/BOOTX64.EFI
payload_kib=$(du -sk --apparent-size "$stage" | awk '{print $1}')
truncate -s "$((payload_kib + payload_kib / 10 + 262144))K" "$data"
mkfs.fat -F 32 -n GBOS "$data" >/dev/null
mcopy -s -i "$data" "$stage" ::/
cp -- "$root/README.md" "$scratch/tree/README.md"

printf 'Assembling hybrid UEFI ISO...\n'
xorriso -as mkisofs -quiet -V GBOS86_T2 \
    -append_partition 2 0xef "$efi" -append_partition 3 0x0c "$data" \
    -appended_part_as_gpt -iso_mbr_part_type 0x00 \
    -e '--interval:appended_partition_2:all::' -no-emul-boot \
    -o "$partial" "$scratch/tree"
xorriso -indev "$partial" -report_el_torito plain -report_system_area plain
mv -n -- "$partial" "$output"
[[ ! -e $partial ]] || fail "output appeared during the build"
printf 'Created %s\n' "$output"
