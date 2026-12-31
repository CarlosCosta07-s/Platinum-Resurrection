# Plano

## Modo de uma tela

Primeira fundação integrada em `runtime/ui.c` e `runtime/ui.h`:

- composição 512x288 (16:9), mantendo a imagem superior 4:3 sem deformá-la;
- preenchimento lateral escurecido derivado da própria cena;
- tela inferior original em painel flutuante;
- mapeamento dos cliques do painel para o touchscreen DS (256x192);
- alternância com F10 e seleção inicial por `PLAT_LAYOUT=single`.

**Limites desta etapa:** ainda não há receitas que reconheçam cenas/overlays de Platinum, redesenho dos menus, nem ampliação real do frustum/campo de visão 3D. A tela inferior continua sendo a imagem original do jogo. O layout DS tradicional continua sendo o fallback.

## Próximos passos técnicos

1. **Validar o primeiro layout em execução** em 16:9 e em janelas redimensionadas; confirmar clique, arrasto e liberação do toque.
2. **Campo de visão 3D:** estudar o caminho de projeção/captura do GX para ampliar o mundo sem esticar o framebuffer DS nem alterar cenas 2D.
3. **Estado do jogo Platinum:** mapear overlays e estruturas relevantes a partir de `pret/pokeplatinum`, com verificações de limites antes de ler memória.
4. **Receitas de interface:** começar pela exploração e pelo menu X; depois equipe, mochila, lojas, Pokédex, PC e batalha.
5. **Kit visual próprio:** painéis, linhas, listas, foco de teclado/controle, rolagem e temas consistentes; todas as ações devem continuar acionando a lógica original do jogo.

O Eidos serve como referência de arquitetura e como origem dos componentes genéricos já compatíveis com a GPLv3. As receitas ligadas a overlays e layouts de Black/White não devem ser copiadas para Platinum.

## Histórico do plano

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
