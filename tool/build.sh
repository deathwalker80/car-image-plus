#!/bin/sh
# builds carimage-tool for QNX 6.5 ARM (NBT EVO hu-omap) with plain clang + ld.lld, the recipe of dme-most and
# nbt-aa-tile (same crt0.S, link-only libc stub, same flags). At run time the head unit's own libc.so.3 and
# ldqnx.so.2 are used. Checks that no compiler helper (__aeabi_*) is needed: libc.so.3 does not have them.
set -e
cd "$(dirname "$0")"
mkdir -p out out/obj
CF="--target=armv7a-unknown-linux-gnueabi -mfloat-abi=soft -marm -O2 -ffreestanding -fno-builtin -mno-unaligned-access"
clang $CF -c crt0.S -o out/obj/crt0.o
clang $CF -fPIC -c libc_stub.c -o out/obj/libc_stub.o
ld.lld -shared -soname libc.so.3 -o out/obj/libc.so.3 out/obj/libc_stub.o
clang $CF -Wall -Wno-unused-function -c carimage_tool.c -o out/obj/carimage_tool.o
ld.lld --hash-style=sysv -z norelro -z nognustack --no-rosegment -z max-page-size=0x1000 \
  --image-base=0x100000 --dynamic-linker=/usr/lib/ldqnx.so.2 -e _start \
  -o out/carimage-tool out/obj/crt0.o out/obj/carimage_tool.o out/obj/libc.so.3
U=$(llvm-nm -u out/carimage-tool | awk '{print $2}' | sort | tr '\n' ' ')
echo "undefined: $U"
for s in $U; do
  case "$s" in __aeabi_*|__udiv*|__div*|__mod*|__umod*|__ashl*|__lshr*|__ashr*) echo "ERROR: compiler helper $s needed"; exit 1;; esac
done
wc -c < out/carimage-tool | tr -d ' ' > out/carimage-tool.size
echo "built out/carimage-tool ($(cat out/carimage-tool.size) bytes)"
( cd out && sha256sum carimage-tool | tee carimage-tool.sha256 )
