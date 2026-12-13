#!/bin/sh
# Builds the plugin libCarImagePlus.so (ARM, QNX 6.5, hu-omap) into plugin/out/, with the recipe of nbt-evo-apps
# (build/build.sh): clang + ld.lld, libc.so.3 from a link-only stub. The two HMI libraries libAppFramework.A.so and
# libCoreFramework.A.so must be in plugin/link/ (from the head unit: they are not in the repository).
set -e
cd "$(dirname "$0")"
for f in libAppFramework.A.so libCoreFramework.A.so; do
  [ -f link/$f ] || { echo "ERROR: link/$f missing - copy it from the head unit (find / -name 'lib*Framework.A.so')"; exit 1; }
done
mkdir -p out
ARM="--target=armv7a-unknown-linux-gnueabi -mfloat-abi=soft -marm -O2 -fPIC -ffreestanding -fno-builtin -mno-unaligned-access"
clang $ARM -nostdlib -shared -fuse-ld=lld -Wl,-soname,libc.so.3 -o out/libc.so.3 link/libc_stub.c
clang++ $ARM -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-stack-protector -fvisibility=hidden \
  -Wall -Wno-unused-function -c car_image_plus.cpp -o out/CarImagePlus.o
ld.lld -shared --hash-style=sysv -z norelro -z nognustack --no-rosegment -z max-page-size=0x1000 --no-undefined \
  -soname libCarImagePlus.so -o out/libCarImagePlus.so out/CarImagePlus.o link/libAppFramework.A.so link/libCoreFramework.A.so out/libc.so.3
rm -f out/CarImagePlus.o
# no compiler helper may be imported: libc.so.3 of the head unit does not export them
if llvm-nm -D --undefined-only out/libCarImagePlus.so | grep -q "__aeabi\|__udiv\|__div\|__mod\|__ash\|__lsh"; then
  echo "ERROR: compiler helpers imported:"; llvm-nm -D --undefined-only out/libCarImagePlus.so | grep "__aeabi\|__udiv\|__div\|__mod\|__ash\|__lsh"; exit 1
fi
echo "OK: out/libCarImagePlus.so ($(wc -c < out/libCarImagePlus.so) bytes)"
llvm-nm -D --undefined-only out/libCarImagePlus.so | awk '{print $2}' | tr '\n' ' '; echo
