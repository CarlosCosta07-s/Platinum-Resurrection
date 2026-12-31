# Plano

## Próximos passos

1. **3D — integração e teste sintético concluídos**: `engine/g3d` está ligado
   à FIFO GX, aos registradores, às texturas via VRAM e à composição das telas.
   O CI liga o motor à memória e à VRAM reais do runtime e envia listas pelas
   rotas `mem_w32`, ponteiro DS e DMA. Geometria e textura PAL16 geram quadros
   não vazios com várias cores. Próximo passo: validar visualmente o
   mapa real com a ROM e corrigir diferenças de comandos, câmera e materiais.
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
direcionadas à FIFO/portas GX. O teste sintético confirma as três rotas de envio,
mas não reproduz a câmera, os materiais nem a ordem de desenho de uma área do
jogo. A validação visual do mapa ainda depende de
executar o jogo com a ROM compatível; o rasterizador não deve ser tratado como
pixel-idêntico ao hardware do DS.


## Validação da ROM

`tools/check_3d_assets.py` analisa a ROM fornecida localmente sem extrair nem
gravar seus dados. Na cópia Pokémon Platinum USA Rev 1 validada nesta sessão,
a análise encontrou 340 arquivos NitroFS, 214 arquivos NARC válidos,
1.030 contêineres BMD0 e 704 BTX0. Todos os contêineres G3D e blocos MDL0/TEX0
passaram pela verificação estrutural. Essa verificação confirma a integridade
dos contêineres, não a correção visual dos modelos no jogo.
