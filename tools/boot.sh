#!/bin/sh
# Compila o C gerado, liga o runtime e executa o boot (sem janela).
set -e
cd "$(dirname "$0")/.."
./tools/build_check.sh
./tools/link.sh
PLAT_ROM="${PLAT_ROM:-platinum.nds}" exec ./build/platinum_boot extract generated/names.tsv "$@"
