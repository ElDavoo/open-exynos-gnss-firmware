#!/usr/bin/env bash
# usage: build.sh [NAME]   - the receiver (default, out/open-gnss-k140.bin) or a program from research/ (hello, chip, cpu, stream, scan, tick, snap, kind)
# needs clang, ld.lld and llvm-objcopy: from the Android NDK in $NDK, or from PATH. DEFS="-DTRACE=1" for much more log
set -e; cd "$(dirname "$(realpath "$0")")"; mkdir -p out; N=${1:-gnss}; B=$(ls -d "$NDK"/toolchains/llvm/prebuilt/*/bin 2>/dev/null | head -1); B=${B:+$B/}
C="${B}clang $DEFS --target=thumbv6m-none-eabi -mcpu=cortex-m0plus -Os -ffreestanding -fno-builtin -fno-delete-null-pointer-checks -ffunction-sections -Ifw -Wall -Wextra"
if [ "$N" = gnss ]; then S="fw/gnss.c fw/chan.c fw/when.c fw/seek.c fw/look.c fw/tone.c fw/raw.c"; T=open-gnss-k140; else S=research/$N.c; T=$N; [ "$N" = tones ] && S="$S fw/tone.c"; fi
O=(); for f in fw/start.S fw/io.c fw/div.c fw/radio.c fw/front.c fw/corr.c fw/sig.c fw/num.c $S; do o=out/$(basename ${f%.*}).o; $C -c $f -o $o; O+=($o); done
${B}ld.lld --gc-sections -T fw/link.ld "${O[@]}" -o out/$T.elf; ${B}llvm-objcopy -O binary out/$T.elf out/$T.bin; ls -l out/$T.bin
