#!/bin/bash
# Build pcm/fdump: a QNX 6.3 SH4 binary for the PCM 3.1, without the QNX SDK.
# Needs gcc-sh4-linux-gnu + binutils (Debian/Ubuntu/WSL: sudo apt install gcc-sh4-linux-gnu)
# and the PCM-Forge SH4 toolchain folder (crt.S + stub_libc.c):
#   ./build_fdump.sh /path/to/PCM-Forge/tools/sh4-toolchain
# Linked with 4 KB page alignment so the binary is ~4.8 KB instead of ~66 KB:
# it is typed into the PCM over the UART, so size is time.
set -eu
TC="${1:?usage: build_fdump.sh <PCM-Forge/tools/sh4-toolchain>}"
HERE="$(cd "$(dirname "$0")" && pwd)"
W="$(mktemp -d)"
cd "$W"
sh4-linux-gnu-gcc -shared -nostdlib -fPIC -Wl,-soname,libc.so.2 "$TC/stub_libc.c" -o libc.so.2
sh4-linux-gnu-gcc -c -O2 -fno-stack-protector -ffreestanding -fno-builtin "$HERE/fdump.c" -o fdump.o
sh4-linux-gnu-gcc -c "$TC/crt.S" -o crt.o
sh4-linux-gnu-ld -o fdump -e _start --dynamic-linker=/usr/lib/ldqnx.so.2 \
  -z max-page-size=0x1000 -z common-page-size=0x1000 -z noseparate-code \
  crt.o fdump.o libc.so.2
sh4-linux-gnu-strip -s -R .comment fdump
cp fdump "$HERE/fdump"
ls -l "$HERE/fdump"
rm -rf "$W"
