# Plano

## Próximos passos

1. **3D**: ligar o `engine/g3d` do eidos aos comandos que hoje são descartados.
   É o que falta para ver o mapa.
2. **Save**: imitar o chip de memória do cartucho em um arquivo.
3. **Som**: o que o ARM7 faria.

Feito: janela com teclado e mouse, para Windows e Linux (SDL2).

## Sobre o eidos como base

O eidos não faz recompilação estática. Ele compila a decompilação de Pokémon
Black/White (aletheia) e substitui o hardware do DS. O que serve aqui é a camada
de hardware, não o código do jogo. O compositor 2D e o mapeamento de VRAM já
foram incorporados.

## Projetos que já existem (vistos em 30/12/2026, não testados aqui)

- [sohamb117/gen4recomp](https://github.com/sohamb117/gen4recomp): declara
  suporte a Platinum USA Rev 1; compila a decompilação pret via WebAssembly.
- [Pokemon-PC/pokeplatinum-pc](https://github.com/Pokemon-PC/pokeplatinum-pc):
  port nativo da decompilação pret.
- [pret/pokeplatinum](https://github.com/pret/pokeplatinum): a decompilação;
  útil como referência de nomes de funções.
