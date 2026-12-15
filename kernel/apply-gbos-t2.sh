#!/bin/sh
set -eu
cd "$1"
patches=$2
git apply "$patches"/1001-* "$patches"/2009-* "$patches"/7001-*
git apply "$patches"/1003-*
sed -i '/^endif # STAGING/i source "drivers/staging/t2bce/Kconfig"\n' drivers/staging/Kconfig
printf '\nobj-$(CONFIG_T2BCE_CORE)\t+= t2bce/\n' >> drivers/staging/Makefile
