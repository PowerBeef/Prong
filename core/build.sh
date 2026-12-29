#!/bin/bash
# Builds core/out/core.js and core.wasm. The first run fetches ares (the commit in ares.commit) and applies ares.patch.
# Needs Emscripten 7: em++ on the PATH, or EMSDK set to where the emsdk is.
# Options by environment: OPT=-O1 for quick builds, ALL=1 to rebuild everything, SUFFIX=x to write to out-x.
set -e
cd "$(dirname "$0")/.."; [ -n "$EMSDK" ] && source "$EMSDK/emsdk_env.sh" 2>/dev/null
if [ ! -d ares ]; then
  git init -q ares; git -C ares fetch -q --depth 1 https://github.com/ares-emulator/ares.git "$(cat core/ares.commit)"; git -C ares checkout -q FETCH_HEAD
  git -C ares apply --whitespace=nowarn ../core/ares.patch; ln -s ../core ares/web
fi
cd ares
OPT=${OPT:--O2}; OUT=web/out${SUFFIX}; mkdir -p $OUT/obj
INC="-Iweb -I. -Iares -Inall -Ithirdparty -Ilibco -Iares/n64/vulkan/parallel-rdp/parallel-rdp -Iweb/rdp/src"
FLAGS="$OPT -std=gnu++20 -msimd128 -msse4.1 -fno-strict-aliasing -fwrapv -DPROFILE_PERFORMANCE -DCORE_N64 -DNALL_NO_THREADS -DVULKAN -DWEBGPU_RDP -w $EXTRA $INC"
SRC="web/port.cpp web/ares.cpp nall/nall/nall.cpp ares/ares/memory/fixed-allocator.cpp ares/component/processor/sm5k/sm5k.cpp ares/component/arcade/dip-switches.cpp"
for m in memory system cartridge cic controller dd mi vi ai pi pif ri si rdram cpu rsp rdp aleck64; do SRC="$SRC ares/n64/$m/$m.cpp"; done
SRC="$SRC $(ls web/rdp/src/*.cpp)"
objs=""; jobs=0
for f in $SRC; do o=$OUT/obj/$(echo $f | tr / _).o; objs="$objs $o"
  if [ ! -f $o ] || [ -n "$ALL" ] || [ -n "$(find $f $(dirname $f)/*.cpp ares/n64 web/rdp/src web/*.hpp web/translate.cpp web/translate-rsp.cpp nall/nall/soft-fpu.hpp \( -path "$(dirname $f)/*.cpp" -o -name "*.hpp" -o -name "*.h" -o -name "translate*.cpp" \) -newer $o -print -quit)" ]; then echo "$f $o"; fi; done > $OUT/obj/jobs.txt
[ -s $OUT/obj/jobs.txt ] && xargs -P "$(nproc)" -L 1 sh -c 'em++ '"$FLAGS"' -c "$0" -o "$1" 2>"$1.txt" || { echo "FAILED $0"; grep -m6 "error:" "$1.txt"; }' < $OUT/obj/jobs.txt
# The two processors come first, which puts them at the lowest addresses (see cpu.cpp).
for f in ares/n64/rsp/rsp.cpp ares/n64/cpu/cpu.cpp $SRC; do o=$OUT/obj/$(echo $f | tr / _).o; [ -f $o ] || exit 1; case " $objs2 " in *" $o "*) ;; *) objs2="$objs2 $o";; esac; done
$NOLINK em++ $OPT -msimd128 $objs2 -o $OUT/core.js --js-library web/library.js -sMODULARIZE=1 -sEXPORT_NAME=N64Core -sALLOW_TABLE_GROWTH=1 -sINITIAL_MEMORY=209715200 -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=1GB -sSTACK_SIZE=1048576 -sFILESYSTEM=0 -sENVIRONMENT=web,worker,node -sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAPU32,HEAPF32,HEAP32,UTF8ToString,wasmTable -sERROR_ON_UNDEFINED_SYMBOLS=1 $LINK 2>&1 | grep -v "warning" | head -30
ls -la $OUT/core.js $OUT/core.wasm | awk '{print $5,$9}'
[ -f $OUT/core.wasm ] && node web/describe.cjs $OUT
