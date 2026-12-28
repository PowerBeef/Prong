#!/bin/bash
# Makes a copy of Playwright's Chromium that draws with Mesa's lavapipe (see software-gpu.c), and prints where it is.
# Then: export CHROME=$(test/software-gpu.sh). Another Chromium than Playwright's can be named after it.
# Needs gcc and mesa-vulkan-drivers. LAVAPIPE names the driver where it isn't in Ubuntu's usual place.
set -e
cd "$(dirname "$0")"
chrome=${1:-$(node -p "require('playwright').chromium.executablePath()")}
copy=$PWD/out/chromium
rm -rf "$copy"; mkdir -p out; cp -rL "$(dirname "$chrome")" "$copy"
# WebGPU opens the library by its name. The rest of the browser goes by the .json, and keeps SwiftShader itself.
mv "$copy/libvk_swiftshader.so" "$copy/libvk_swiftshader_real.so"
sed -i 's/libvk_swiftshader.so/libvk_swiftshader_real.so/' "$copy/vk_swiftshader_icd.json"
gcc -shared -fPIC -O1 -fvisibility=hidden ${LAVAPIPE:+-DLAVAPIPE="\"$LAVAPIPE\""} software-gpu.c -o "$copy/libvk_swiftshader.so" -ldl
echo "$copy/$(basename "$chrome")"
