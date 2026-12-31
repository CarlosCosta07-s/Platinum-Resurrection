# Plano

## Próximos passos

1. **3D — primeira integração concluída**: `engine/g3d` está ligado à FIFO
   GX, aos registradores, às texturas via VRAM e à composição das telas. Próximo
   passo: executar com a ROM e corrigir diferenças visuais/ordem de comandos.
2. **Save**: imitar o chip de memória do cartucho em um arquivo.
3. **Som**: implementar o caminho do ARM7, em vez dos retornos fixos atuais.

Feito: janela com teclado e mouse para Windows e Linux (SDL2), compositor 2D e
primeira integração do renderizador 3D de software.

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


## Limites atuais da integração 3D

O renderizador de software do eidos processa o fluxo GX e entrega o quadro
3D RGBA ao compositor 2D. A integração do port também encaminha listas enviadas
por `MI_SendGXCommandAsync`, gravações pela janela de I/O e transferências DMA
direcionadas à FIFO/portas GX. A validação visual do mapa ainda depende de
executar o jogo com a ROM compatível; o rasterizador não deve ser tratado como
pixel-idêntico ao hardware do DS.
