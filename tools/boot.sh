#!/bin/sh
# Compila o C gerado, liga o runtime e executa o boot (sem janela).
set -e
cd "$(dirname "$0")/.."
./tools/build_check.sh
for f in main memory hle; do
    ${CC:-gcc} -std=c11 -O2 -Wall -Wextra -Iruntime -c runtime/$f.c -o build/$f.o
done
${CC:-gcc} build/main.o build/memory.o build/hle.o -Wl,--whole-archive build/libplatinum_arm9.a -Wl,--no-whole-archive -o build/platinum_boot
PLAT_ROM="${PLAT_ROM:-platinum.nds}" exec ./build/platinum_boot extract generated/names.tsv "$@"
