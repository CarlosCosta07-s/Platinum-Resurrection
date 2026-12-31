# Plano

## Estado atual

- Port nativo por recompilação estática; trabalho concentrado na branch `main`.
- Janela SDL2, teclado, mouse, compositor 2D e renderizador GX de software integrados.
- O modo de uma tela tem uma primeira composição experimental (512x288) integrada ao caminho de apresentação.

## Modo de uma tela

A fundação está em `runtime/ui.c` e `runtime/ui.h`:

- composição 512x288 (16:9), mantendo a imagem superior 4:3 sem deformá-la;
- preenchimento lateral escurecido derivado da própria cena;
- tela inferior original apresentada em painel flutuante;
- mapeamento do painel para o touchscreen DS (256x192);
- alternância com F10 e seleção inicial por `PLAT_LAYOUT=single`.

**Limites desta etapa:** ainda não há receitas que reconheçam cenas/overlays de Platinum, redesenho dos menus, nem ampliação real do campo de visão 3D. A tela inferior continua sendo a imagem original do jogo. O layout DS tradicional continua disponível como fallback.

## Próximos passos

1. **Validar o primeiro layout em execução** em 16:9 e em janelas redimensionadas; confirmar clique, arrasto e liberação do toque.
2. **Campo de visão 3D:** estudar o caminho de projeção/captura do GX para ampliar o mundo sem esticar o framebuffer DS nem alterar cenas 2D.
3. **Estado do jogo Platinum:** mapear overlays e estruturas relevantes a partir de `pret/pokeplatinum`, com verificações de limites antes de ler memória.
4. **Receitas de interface:** começar pela exploração e pelo menu X; depois equipe, mochila, lojas, Pokédex, PC e batalha.
5. **Kit visual próprio:** painéis, linhas, listas, foco de teclado/controle, rolagem e temas consistentes; todas as ações devem continuar acionando a lógica original do jogo.

## Sobre o Eidos como base

O Eidos serve como referência para a separação entre apresentação, identificação de cena, receitas de interface e encaminhamento de entrada. O compositor 2D e o mecanismo 3D de software já fazem parte do port. As receitas ligadas a overlays e layouts de Black/White não devem ser copiadas para Platinum: os estados e layouts precisam ser identificados na decompilação `pret/pokeplatinum`.

## Outros projetos de referência

- [sohamb117/gen4recomp](https://github.com/sohamb117/gen4recomp): declara suporte a Platinum USA Rev 1; compila a decompilação pret via WebAssembly.
- [Pokemon-PC/pokeplatinum-pc](https://github.com/Pokemon-PC/pokeplatinum-pc): port nativo da decompilação pret.
- [pret/pokeplatinum](https://github.com/pret/pokeplatinum): referência para nomes de funções, estruturas e overlays.

## Limites atuais do port

- O 3D foi conferido visualmente no quarto, na casa e em Twinleaf Town. Não foi comparado pixel a pixel com um console.
- Não há relógio de ciclos. O VBlank chega quando o jogo para para esperar por ele ou, durante carregamentos, depois de certa quantidade de trabalho e de leitura do cartucho (`runtime/hle.c`). Os valores são estimativas.
- O ARM7 não é executado; som e save continuam pendentes.

## Validação dos assets

`tools/check_3d_assets.py` analisa a ROM fornecida localmente sem gravar os dados do jogo no repositório. Na cópia Pokémon Platinum USA Rev 1 validada anteriormente, a análise encontrou 340 arquivos NitroFS, 214 arquivos NARC válidos, 1.030 contêineres BMD0 e 704 BTX0. Essa verificação confirma a integridade estrutural dos contêineres, não a correção visual dos modelos no jogo.
