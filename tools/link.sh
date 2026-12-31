#!/bin/sh
# Compila o runtime e o renderizador 2D e liga com o código já recompilado.
set -e
cd "$(dirname "$0")/.."
E=third_party/eidos
INC="-Iruntime -I$E/sdk -I$E/engine/g2d -I$E/engine/frame"
rm -rf build/rt && mkdir -p build/rt
for f in runtime/main.c runtime/memory.c runtime/vram.c runtime/hle.c runtime/video.c; do
    ${CC:-gcc} -std=gnu11 -O2 -Wall -Wextra $INC -c $f -o build/rt/$(basename $f .c).o
done
for f in $E/engine/g2d/*.c; do
    ${CC:-gcc} -std=gnu11 -O2 -ffunction-sections $INC -c $f -o build/rt/g2d_$(basename $f .c).o
done
${CC:-gcc} build/rt/*.o -Wl,--gc-sections -Wl,--whole-archive build/libplatinum_arm9.a \
    -Wl,--no-whole-archive -pthread -o build/platinum_boot
