# Plano

## Próximos passos

1. **Mapa de memória** do DS (RAM, ITCM, DTCM, VRAM, registradores) e boot a
   partir de `0x02000800`, registrando o primeiro ponto em que o jogo espera o
   hardware. O `crt0` ainda enxerga o campo `compressed_static_end`; o runtime
   precisa zerá-lo, porque o ARM9 extraído já está descomprimido.
2. **SDK**: interrupções, DMA, timers, divisão/raiz, threads, cartão (arquivos
   e save) e a conversa com o ARM7 (IPC).
3. **Vídeo 2D e 3D, som e entrada**, aproveitando o
   [eidos](https://github.com/Project-Holon/eidos) (`engine/g2d`, `engine/g3d`,
   `engine/audio`, `sdk/arm7`). O eidos é GPLv3: ao incorporar esse código, este
   repositório precisa adotar a mesma licença.

## Sobre o eidos como base

O eidos não faz recompilação estática. Ele compila a decompilação de Pokémon
Black/White (aletheia) e substitui o hardware do DS. O que serve aqui é a camada
de hardware, não o código do jogo.

## Projetos que já existem (vistos em 30/12/2026, não testados aqui)

- [sohamb117/gen4recomp](https://github.com/sohamb117/gen4recomp): declara
  suporte a Platinum USA Rev 1; compila a decompilação pret via WebAssembly.
- [Pokemon-PC/pokeplatinum-pc](https://github.com/Pokemon-PC/pokeplatinum-pc):
  port nativo da decompilação pret.
- [pret/pokeplatinum](https://github.com/pret/pokeplatinum): a decompilação;
  útil como referência de nomes de funções.
