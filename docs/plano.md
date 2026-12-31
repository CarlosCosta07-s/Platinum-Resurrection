# Plano

## Próximos passos

1. **Batalhas e mais mapas**: jogar além da primeira cidade e corrigir o que
   parar ou sair errado.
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


## Limites atuais

- O 3D foi conferido visualmente no quarto, na casa e em Twinleaf Town. Não foi
  comparado pixel a pixel com um console.
- Não há relógio de ciclos. O VBlank chega quando o jogo para para esperar por
  ele ou, durante carregamentos, depois de certa quantidade de trabalho e de
  leitura do cartucho (`runtime/hle.c`). Os valores são estimativas.
- O relógio do console (RTC) não é imitado.

## Validação da ROM

`tools/check_3d_assets.py` analisa a ROM fornecida localmente sem extrair nem
gravar seus dados. Na cópia Pokémon Platinum USA Rev 1 validada nesta sessão,
a análise encontrou 340 arquivos NitroFS, 214 arquivos NARC válidos,
1.030 contêineres BMD0 e 704 BTX0. Todos os contêineres G3D e blocos MDL0/TEX0
passaram pela verificação estrutural. Essa verificação confirma a integridade
dos contêineres, não a correção visual dos modelos no jogo.
