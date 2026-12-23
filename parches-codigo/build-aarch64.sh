#!/bin/bash
set -e
cd "$(dirname "$0")/.."
WB=../portmaster-witchblast/work
CXX=$WB/cross-bin-jammy/aarch64-cxx
CC=$WB/cross-bin-jammy/aarch64-cc
mkdir -p work/obj-aarch64 work/stubs
ls src/src/main.cpp src/src/*/*.cpp > work/obj-aarch64/list.txt
cat work/obj-aarch64/list.txt | xargs -P 4 -I{} sh -c 'o=work/obj-aarch64/$(echo {} | tr "/." "__").o; ../portmaster-witchblast/work/cross-bin-jammy/aarch64-cxx -std=c++11 -O2 -w -Iwork -Isrc/include -D_USE_MATH_DEFINES -D_REENTRANT -DSDL_DISABLE_IMMINTRIN_H -c {} -o $o'
$CXX -std=c++11 -O2 -w -Iwork -Isrc/include -isystem $WB/sdl-prefix/include -isystem $WB/sdl-prefix/include/SDL2 -isystem $WB/include-gles -D_REENTRANT -DSDL_DISABLE_IMMINTRIN_H -c work/shim.cpp -o work/obj-aarch64/shim.o
$CC -O2 -w -c work/compat-symbols.c -o work/obj-aarch64/compat.o
for soname in libSDL2-2.0.so.0 libSDL2_image-2.0.so.0 libSDL2_mixer-2.0.so.0 libSDL2_ttf-2.0.so.0 libGL.so.1; do
  $CC -shared -nostdlib -Wl,-soname,$soname -o work/stubs/$soname -x c /dev/null
done
$CXX -o work/marsshooter.aarch64 work/obj-aarch64/*.o \
  -L work/stubs -Wl,--wrap=glViewport \
  -Wl,--no-as-needed -Wl,--unresolved-symbols=ignore-in-object-files \
  -static-libstdc++ -static-libgcc \
  -Wl,-rpath,'$ORIGIN/gl4es.aarch64' -Wl,-rpath,'$ORIGIN/libs.aarch64' \
  -l:libSDL2-2.0.so.0 -l:libSDL2_image-2.0.so.0 -l:libSDL2_mixer-2.0.so.0 \
  -l:libSDL2_ttf-2.0.so.0 -l:libGL.so.1 -Wl,--no-as-needed -lm -lpthread -ldl -Wl,-z,now
python3 $WB/nop-pac-bti.py work/marsshooter.aarch64 || true
echo built work/marsshooter.aarch64
