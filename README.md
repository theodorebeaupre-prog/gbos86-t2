<div align="center">

# gbOS86 for Intel Macs with T2

**Boot gbOS86 on a 2018 MacBook Pro. Build your own UEFI installer.**

[Build the ISO](#build-the-iso) · [Boot the installer](#boot-the-installer) · [Hardware status](#hardware-status)

</div>

---

This port brings gbOS86 to Intel MacBooks with Apple's T2 chip. It combines a T2-patched Linux kernel with a GRUB boot path tested on a 2018 MacBook Pro. The port also adds a two-finger scroll helper and turns the Touch Bar into a full-width Glowbar with charging, notification, and Gemini effects.

## Build the ISO

Use an **x86-64 Linux** machine or VM. On Debian or Ubuntu, install the build tools:

```bash
sudo apt-get install build-essential pkg-config libdrm-dev libpciaccess-dev \
  xorriso dosfstools mtools binutils
```

You need two local inputs from a prepared T2 installer:

| Input | What to provide |
| --- | --- |
| **gbOS payload** | A clean copy of the installer USB's `gbos/` directory, including `super.img`, `super.layout`, and modules that match the T2 kernel. |
| **T2 EFI loader** | The standalone x86-64 `GBOST2X86.EFI` with the embedded T2 kernel. |

```bash
git clone https://github.com/theodorebeaupre-prog/gbos86-t2.git
cd gbos86-t2
./build-iso.sh /path/to/gbos /path/to/GBOST2X86.EFI gbOS86-T2.iso
```

The script compiles the trackpad and Glowbar programs, bundles the quick updater, and creates a hybrid image with an EFI boot partition and a writable `GBOS` partition. It writes an ISO file only. If you are preparing the payload from [upstream gbos-x86](https://github.com/linuxkid473/gbos-x86) at commit `c1026f1`, apply the patches under `installer/` before copying its `usb/` files into your payload. The Android image, matching T2 modules, and Apple firmware must be supplied locally.

## Boot the installer

1. Write `gbOS86-T2.iso` **as a raw disk image** to a USB stick. This erases the selected USB stick.
2. On the Intel Mac, hold **Option (⌥)** at startup and choose **EFI Boot**.
3. Choose **gbOS86 T2 x86 handoff** in GRUB. The integrated-graphics entry is available as a fallback.
4. For an existing T2 install, choose **4 — Quick peripherals update**. A clean installation erases the selected internal drive and requires confirmation.

The writable partition is intended for USB use. The build script reports the EFI boot catalog and partition layout so you can check the output before flashing.

## Hardware status

| Feature | What has been verified |
| --- | --- |
| **Boot and desktop** | The T2 GRUB handoff reached the gbOS86 desktop on the 2018 MacBook Pro. |
| **Broadcom Wi-Fi** | Network scanning worked with model-specific firmware. Connection reliability still needs testing. |
| **Trackpad** | Pointer movement worked. The revised two-finger scroll helper passes its report-parser test and still needs hardware validation. |
| **Glowbar** | The renderer and Touch Bar startup scripts are included. Fn display and reactive effects still need hardware validation. |
| **Power and sleep** | The power key was detected. Sleep and resume remain unverified. |

## Source map

- [`build-iso.sh`](build-iso.sh) — ISO assembly
- [`boot/`](boot/) — GRUB menu and kernel handoff
- [`kernel/`](kernel/) — kernel build changes and [t2linux](https://github.com/t2linux/linux-t2-patches) patches
- [`installer/`](installer/) — installer integration and quick updater
- [`trackpad/`](trackpad/) — scroll helper and parser test
- [`glowbar/`](glowbar/) — Touch Bar rendering and event handling
