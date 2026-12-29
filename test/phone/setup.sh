#!/bin/bash
# Makes the phone that test/phone.cjs counts on, in test/out/phone: QEMU, which runs ARM programs on a PC, with the
# counter from count.c, and Node for ARM, which has the same engine as Chrome on Android. Does nothing if it is there.
# Needs Linux with gcc, ninja, python3-venv, libglib2.0-dev, and libstdc++6-arm64-cross and libatomic1-arm64-cross.
set -e
cd "$(dirname "$0")"; here=$PWD; mkdir -p ../out/phone; cd ../out/phone
QEMU=11.2.0; NODE=24.24.0
fetch() { # address, checksum
  [ -f "$(basename "$1")" ] || curl -fsSL --retry 5 --retry-all-errors -o "$(basename "$1")" "$1"
  echo "$2  $(basename "$1")" | sha256sum -c --quiet
}
if [ ! -x node ]; then
  fetch https://nodejs.org/dist/v$NODE/node-v$NODE-linux-arm64.tar.xz 1d72b6c0f94bed300f455af7a57c373b1b899cf6768c51176b336a200db5de31
  tar xf node-v$NODE-linux-arm64.tar.xz --strip-components=2 node-v$NODE-linux-arm64/bin/node; rm node-*.tar.xz
fi
if [ ! -x qemu ]; then
  fetch https://download.qemu.org/qemu-$QEMU.tar.xz baae6eac4a6dbeffaff194e23f0fe7f72514480071bb2d0f0e9b70c3b4aaded5
  tar xf qemu-$QEMU.tar.xz; mkdir -p qemu-$QEMU/build; cd qemu-$QEMU/build
  ../configure --target-list=aarch64-linux-user --without-default-features --enable-linux-user --enable-tcg --enable-plugins --disable-werror > configure.txt || { tail -20 configure.txt; exit 1; }
  ninja qemu-aarch64 > ninja.txt || { tail -20 ninja.txt; exit 1; }
  strip -o ../../qemu.new qemu-aarch64; cd ../..
  cp qemu-$QEMU/include/plugins/qemu-plugin.h .; rm -rf qemu-$QEMU qemu-$QEMU.tar.xz; mv qemu.new qemu
fi
gcc -O2 -shared -fPIC -I. $(pkg-config --cflags glib-2.0) -o count.so "$here/count.c"
