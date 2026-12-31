#!/bin/sh
# Compila todo o C gerado (não liga um executável do jogo; isso precisa do runtime de hardware).
set -e
cd "$(dirname "$0")/.."
rm -rf build/obj build/libplatinum_arm9.a
mkdir -p build/obj
JOBS=${JOBS:-$(nproc)}
sed 's/\.c$//' generated/files.txt | xargs -P "$JOBS" -I{} \
    ${CC:-gcc} -std=c11 -O1 -Iruntime -c generated/{}.c -o build/obj/{}.o
${CC:-gcc} -std=c11 -O2 -Wall -Wextra -Iruntime -c runtime/dispatch.c -o build/obj/dispatch.o
ar rcs build/libplatinum_arm9.a build/obj/*.o
echo "OK: build/libplatinum_arm9.a"
