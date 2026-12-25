#!/usr/bin/env bash
# Installs what the build needs on Arch Linux: the packages, and devkitPro's repositories if pacman does not know them yet
# (https://devkitpro.org/wiki/devkitPro_pacman). build.cmd runs it in the Linux it makes on Windows.
#
#   sudo bash setup-arch.sh
set -euo pipefail
[ "$(id -u)" = 0 ] || exec sudo bash "$0"
command -v pacman > /dev/null || { echo "this script is for Arch Linux (pacman)"; exit 1; }

HOST=(clang cmake ninja git python python-numpy xxhash glslang directx-shader-compiler pkgconf libx11 wayland)
SWITCH=(devkita64-gcc devkita64-cmake libnx deko3d uam general-tools switch-cmake switch-tools switch-pkg-config
  switch-libopus switch-zlib)
if pacman -Qq "${HOST[@]}" "${SWITCH[@]}" > /dev/null 2>&1; then exit 0; fi

# A new Arch image has no keys yet.
if ! pacman-key --list-keys > /dev/null 2>&1; then
  echo "preparing pacman's keys"
  pacman-key --init > /dev/null 2>&1
  pacman-key --populate archlinux > /dev/null 2>&1
fi
install() { pacman "$@" --noconfirm --needed || pacman "$@" --noconfirm --needed --disable-sandbox; }  # old WSL kernels
echo "installing the packages"
install -Syu "${HOST[@]}"
if ! grep -q '^\[dkp-libs\]' /etc/pacman.conf; then
  KEY=BC26F752D25B92CE272E0F44F7FD5492264BB9D0
  pacman-key --recv-keys $KEY --keyserver keyserver.ubuntu.com
  pacman-key --lsign-key $KEY
  install -U https://pkg.devkitpro.org/devkitpro-keyring.pkg.tar.zst
  printf '\n[dkp-libs]\nServer = https://pkg.devkitpro.org/packages\n\n[dkp-linux]\nServer = https://pkg.devkitpro.org/packages/linux/$arch/\n' \
    >> /etc/pacman.conf
fi
install -Sy "${SWITCH[@]}"
