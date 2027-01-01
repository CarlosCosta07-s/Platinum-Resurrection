# Plano de desenvolvimento

## Estado atual

- Port nativo por recompilação estática; todo o trabalho permanece na branch `main`.
- Janela SDL2, teclado, mouse e controles SDL GameController com remapeamento persistente dos 12 comandos DS.
- Renderizador GX de software, compositor 2D e cache persistente de texturas integrados.
- Modo widescreen experimental com câmera 16:9, painel de toque e resolução interna 3D opcional em 2x.
- Seletor persistente de layout gráfico na aba Video: tela única widescreen ou duas telas clássicas; o atalho F10 usa e salva a mesma preferência.
- Profiling próprio, opcional por variável de ambiente, para medir fases de jogo, GX, geometria, rasterização, 2D, interface e apresentação.
- A infraestrutura de áudio valida SDAT/SWAR/SWAV, decodifica PCM8, PCM16 e IMA-ADPCM e interpreta o cabeçalho, tracks e eventos SSEQ. Execução SSEQ em tempo real, instrumentos SBNK, driver PXI, mixer e saída SDL2 ainda pendentes. O ARM7 não é executado; o armazenamento de save ainda exige validação funcional com ROM local.

## Áudio nativo (em andamento)

A arquitetura usa como referência a separação de responsabilidades do Eidos, com implementação própria adaptada ao fluxo de Pokémon Platinum:

- **Recursos:** runtime/audio_sdat.c valida o SDAT e expõe as tabelas SYMB/INFO/FAT, registros SEQ/BANK/WAVARC/PLAYER e arquivos internos sem copiá-los para o repositório.
- **Amostras:** runtime/audio_wave.c lê SWAR/SWAV e decodifica PCM8, PCM16 e IMA-ADPCM, preservando a posição de loop.
- **ROM:** runtime/audio_assets.c abre data/sound/pl_sound_data.sdat diretamente da ROM fornecida pelo usuário. Os arquivos e amostras originais não são distribuídos.
- **Estado real:** ainda não há reprodução audível. O hook PXI em runtime/hle.c continua simulando o término das listas; não deve ser confundido com o driver final.

Próximas partes: interpretar SSEQ; carregar instrumentos e zonas de SBNK/SWAR; implementar players/tracks e os 16 canais de hardware; processar as listas do driver de som via PXI; misturar em blocos fixos e entregar ao SDL2. A renderização em tempo real deverá evitar alocações e bloqueios, manter o estado entre blocos e usar fila limitada para desacoplar o jogo do dispositivo de áudio. O primeiro teste automatizado usa contêineres sintéticos e não substitui a comparação com o áudio original em uma ROM local.

## Controles configuráveis

A aba **Controls** das opções do port agora oferece remapeamento de teclado e gamepad para os doze comandos lógicos do DS (A, B, Select, Start, direções, L, R, X e Y).

- Os valores padrão preservam o mapeamento anterior: teclado X/Z, setas, Enter, Backspace/Shift direito, W/Q e S/A; gamepad A/B, direcional, Start/Back, ombros, X e Y.
- A troca é feita por captura: selecione a ação, escolha a coluna Keyboard ou Gamepad e pressione A; Esc cancela a captura.
- Quando um vínculo já pertence a outra ação, os dois são trocados para evitar comandos duplicados.
- Atalhos globais como Esc, Tab, C, F1 e F7–F11 são reservados e não podem ser atribuídos como botões de jogo.
- A configuração é armazenada em `controls.cfg`, separada de `settings.cfg`, na pasta de preferências do aplicativo. Isso mantém as opções gráficas e o armazenamento de saves independentes.
- O teste `tests/test_bindings.c` cobre padrões, trocas, rejeição de teclas reservadas, rótulos e persistência; `tests/test_options.c` cobre captura, navegação por mouse e preferências da aba Comfort.
- **Auto Run:** quando ativado, injeta o botão B apenas enquanto uma direção está pressionada no campo livre. Menus, diálogos, opções e ficha do treinador suspendem a injeção; a opção vem desligada por padrão.
- **Move Stick Deadzone:** quatro níveis; o padrão `Original` mantém o limite anterior de 16000.
- **Touch Stick Deadzone:** quatro níveis; o padrão `Original` mantém o limite anterior de 8000.
- **Touch Cursor Speed:** quatro níveis; o padrão `Normal` mantém o divisor anterior de 40. As preferências continuam em `settings.cfg`.
- `tests/test_autorun.c` verifica a política de corrida em movimento livre e a preservação da entrada em menus, diálogos, ficha e fora do campo.

O mecanismo altera somente a conversão de entrada do host para os bits de botão do DS. Não modifica as rotinas de entrada recompiladas do jogo, os callbacks de menu nem os dados da ROM. As zonas mortas são aplicadas no host SDL antes de converter os eixos em botões lógicos do DS.

## Desempenho, qualidade e câmera

### Câmera widescreen

O motor já fornece `g3d_hw_set_view_scale(kx, ky)`. Esse ajuste atua no clip matrix que é usado tanto pelos vértices quanto pelos testes GX de visibilidade, evitando o erro de ampliar apenas a imagem final e deixar o culling no campo 4:3.

- Preset **Widescreen**: fator horizontal 0,75 e vertical 1,0.
- **Widescreen amplo**: afasta a câmera proporcionalmente nos dois eixos.
- **Widescreen aproximado**: aproxima proporcionalmente nos dois eixos.
- A relação horizontal/vertical é mantida para que modelos e sprites não fiquem deformados.
- F9 alterna os presets; F10 volta ao modo DS e restaura a projeção original.
- `PLAT_CAMERA=wide|relaxed|close` seleciona o preset inicial.

**Limite conhecido:** ampliar o campo de visão pode revelar limites da área de mapas que o próprio jogo carregou. O port ainda não implementa expansão de blocos de mapa nem preenchimento de bordas para Platinum; isso precisa ser medido em cada tipo de mapa antes de considerar a câmera pronta.

### Resolução 3D interna

A integração usa `g3d_hw_set_scale` e `g2d_hw_render_dsmem_scaled`, que mantêm a renderização 3D e a composição 2D na mesma escala. A imagem 2D continua com a arte original ampliada por blocos, enquanto a geometria 3D é rasterizada em mais pixels. Capturas de tela e dados DS permanecem no formato esperado pelo jogo.

- 1x é o padrão e prioriza desempenho.
- 2x aumenta cada dimensão pela metade do dobro (quatro vezes a quantidade de pixels) e melhora bordas/curvas do 3D.
- F7 alterna 1x/2x; `PLAT_3D_SCALE=2` inicia em 2x.
- A escala é limitada a 2x até que medições reais indiquem margem para valores maiores.

### Apresentação e otimização

- O compositor widescreen escreve diretamente o mundo em toda a área 16:9, sem uma segunda cópia escurecida do mesmo quadro para preencher laterais.
- A ampliação de pixels usa passos fixos 2x/1,5x, evitando divisões por pixel.
- O modo DS empilha os dois quadros na escala interna atual.
- F8 alterna filtragem nearest (padrão, nítida para pixel art) e linear (suave).
- O limitador de quadros evita espera ativa contínua, cedendo tempo de CPU ao sistema.
- SDL GameController mapeia direcional, analógico, A/B/X/Y, Start/Back e ombros para os controles DS.
- `PLAT_FPS=1` mostra a taxa de quadros para comparação de desempenho.
- `PLAT_PROFILE=1` mostra média e pico por quadro das fases medidas; `PLAT_PROFILE_EVERY` altera a quantidade de quadros por janela de amostragem.

## Próximas tarefas técnicas

1. **Áudio:** implementar sequenciador SSEQ, instrumentos SBNK/SWAR, driver PXI, mixer e saída SDL2; validar músicas, efeitos e sincronização com a execução do jogo.
2. **Perfilamento com cenas reais:** coletar medições em interiores, Twinleaf Town, rotas e transições, comparando 1x/2x, layout DS/widescreen e filtros. O perfil atual mede tempo de CPU por fase; memória e taxa de acerto do cache ainda precisam de instrumentação própria.
3. **Limites de câmera/mapa:** testar cidades, interiores, rotas, pontes e transições; identificar quando o campo alargado ultrapassa os blocos carregados e projetar uma expansão segura da janela de mapas.
4. **Qualidade 3D:** comparar capturas com uma referência confiável do mesmo jogo para encontrar diferenças de geometria, transparência, textura, iluminação, sombras, fog e depth buffer.
5. **Escala adaptativa:** só considerar 3x ou escala dinâmica depois de medir o custo de 2x em máquinas modestas e confirmar que 2D, capturas e toque continuam sincronizados.
6. **Compatibilidade de PC:** validar redimensionamento, fullscreen, proporções 16:9/16:10/21:9, limites de FPS e controles em Windows e Linux.
7. **Infraestrutura de jogo:** continuar o trabalho independente de som, save, ARM7 e compatibilidade de cenas.

A implementação específica dos menus de uma tela e das receitas de cena de Pokémon Platinum permanece uma trilha separada; a prioridade deste plano é renderização, câmera, desempenho, evolução do conforto e estabilidade do port. O remapeamento básico de controles já está implementado; zonas mortas, sensibilidade dos analógicos e remapeamento de atalhos globais continuam fora desta etapa.

## Sistema de save nativo

A primeira etapa do armazenamento próprio está implementada em `runtime/save_store.c`:

- Quatro arquivos independentes para saves manuais e um quinto arquivo exclusivo para autosave. Cada gravação do jogo concluída atualiza também um checkpoint automático, sem transformar falha do backup em falha do save manual.
- Contêiner binário `PRSV` versionado, com identificação do slot, tamanho do payload, geração e CRC32 do cabeçalho e dos dados.
- Gravação por arquivo temporário, sincronização em disco e substituição atômica; a cópia anterior é preservada como backup.
- Leitura com validação e recuperação automática a partir do backup quando o arquivo principal está ausente ou corrompido.
- Pasta de dados do aplicativo por padrão, com `PLAT_SAVE_DIR` para indicar uma pasta alternativa.

A ponte de compatibilidade também está conectada às três rotinas globais do jogo `SaveData_CardBackupType`, `SaveData_CardLoad` e `SaveData_CardSave`. Ela mantém um espelho de 512 KiB (128 setores de 4 KiB) e persiste esse conteúdo no slot manual selecionado. O formato lógico, os blocos e as verificações internas de Pokémon Platinum permanecem intactos; o port não simula o chip Flash nem o protocolo SPI.

**Limites desta etapa:** a seleção do slot é temporariamente feita por `PLAT_SAVE_SLOT=1..4` (padrão 1). O autosave é atualizado após cada gravação de cartão bem-sucedida e pode ser restaurado programaticamente para um slot manual por `save_compat_restore_autosave()`; essa restauração deve ocorrer antes do boot do jogo. Ainda falta conectar a escolha de restauração ao fluxo de inicialização. A integração completa continua precisando de validação com ROM local em execução real.

## Save Center

O runtime abre o **Save Center**, parte da mesma linguagem visual da nova interface. A tela apresenta os quatro slots manuais, status e geração, além do autosave em uma área separada. A aba Continue seleciona o slot de inicialização. A aba Manage (Tab) permite apagar slots manuais ou restaurar o checkpoint automático para o slot selecionado, sempre com confirmação explícita; o arquivo de autosave é preservado após a restauração. A troca do slot ativo acontece antes do boot, pois substituir os dados de save de uma partida já carregada exige reinicializar o estado do jogo.

## Menus nativos e tela única

A implementação começou pelo menu de pausa e agora cobre menus simples baseados em `Menu`/ `StringList` e listas roláveis baseadas em `ListMenu`:

- O hook observa `StartMenu_Main` e lê a lista de opções desbloqueadas, o estado e o cursor da estrutura original.
- Hooks adicionais em `Menu_ProcessInput` e `Menu_ProcessInputWithSound` reconhecem menus simples `Menu` usados pelo jogo, lendo a `MenuTemplate`, a `StringList`, os textos `String`, a janela e o cursor.
- O hook de `ListMenu_ProcessInput` lê o layout ARM de 32 bits da estrutura `ListMenu`, incluindo os offsets de `listPos` e `cursorPos`, a janela, os textos e o limite de linhas visíveis. A camada visual distingue `MENU_HEADER` dos itens selecionáveis e acompanha listas já roladas.
- A renderização nativa redesenha a janela e os textos na tela correspondente, usando as coordenadas e dimensões da `Window`; a lista não é estática nem depende de nomes de opções codificados.
- A camada visual não recebe entrada, não altera o cursor em memória e não dispara callbacks: navegação, confirmação, cancelamento e ações continuam no código recompilado original.
- A camada é renderizada tanto no layout DS quanto no modo de tela única. Neste último, o painel da tela inferior cresce temporariamente quando qualquer uma dessas famílias está ativa; o mundo continua visível ao fundo.
- O menu de pausa foi reimaginado como um painel integral de navegação: lista de categorias à esquerda e área de conteúdo contextual à direita, com cartões, ícones próprios, hierarquia de informação e referências de azul/platinum e dourado.
- Ao destacar Save, a área de conteúdo abre um Save Center com os quatro slots, o slot ativo e o estado do autosave separado. O comando A ainda encaminha para o fluxo de gravação original do jogo, que salva no slot ativo.
- Menus simples de escolha/confirmação também adotam a moldura e o destaque da nova identidade, preservando textos, cursor e callback originais.
- Listas roláveis usam cartões claros, cabeçalhos próprios e seleção azul-prateada com acento dourado; a renderização permanece somente visual e não substitui a navegação original.
- A Bolsa é reconhecida pelo ponteiro `BagController` em `ListMenuTemplate.parent`. A camada própria lê o `BagContext`, os bolsos acessíveis e os itens/quantidades de cada `BagItem`, sem modificar dados ou callbacks. A tela superior ganha abas e uma lista redesenhada; a tela inferior recebe um seletor de bolsos com cartão central para a categoria e o item em foco. Os botões são desenhados sobre os mesmos centros das áreas de toque originais, sem alterar os retângulos nem os callbacks de toque. A região da arte animada original da mochila é deixada sem pintura para continuar visível.
- A decompilação de Platinum referencia a mochila por recursos de sprite 2D (NCGR/NCER/NANR), com escala/animacão, e não por um modelo 3D independente. A apresentação original é preservada; o redesenho se concentra na interface que a envolve.
- A lista nova mantém as anotações do jogo: numeração e quantidades de TMs, numeração de HMs sem contador, numeração de berries e ausência de quantidade comum em itens-chave. O painel de ações continua modal e a entrada/seleção continua no jogo original.
- A área inferior de descrição e o ícone do item continuam sendo desenhados pelo jogo nesta primeira passagem. A próxima etapa deverá substituir visualmente essa área sem perder descrições, mensagens especiais ou as informações de tipo/PP/poder/precisão dos TMs e HMs.

**Limites da etapa:** a camada genérica de `ListMenu` e a primeira apresentação própria da Bolsa estão integradas, mas ainda precisam de verificação visual com a ROM. A descrição inferior continua no layout original. Menus da equipe, batalha e aplicações maiores ainda exigem migração individual. A aparência de todos os menus ainda não foi validada em execução real com ROM; a CI cobre estruturas e renderização sintéticas. A troca de slot durante a sessão não é oferecida: o slot ativo é selecionado no Save Center antes do boot, e o autosave continua reservado sem política de gravação definida.

## Sobre o Eidos como base

O Eidos é a referência arquitetural para apresentação unificada, mas seus endereços e receitas de Pokémon Black/White não podem ser reutilizados como se fossem os de Platinum. O port já incorpora o compositor 2D e o motor GX de software, incluindo APIs genéricas de escala interna e ajuste do clip matrix. As integrações específicas de Platinum devem continuar sendo fundamentadas na decompilação [pret/pokeplatinum](https://github.com/pret/pokeplatinum).

## Projetos de referência

- [Project-Holon/eidos](https://github.com/Project-Holon/eidos): arquitetura de modo de uma tela, câmera widescreen e escala interna.
- [pret/pokeplatinum](https://github.com/pret/pokeplatinum): decompilação de referência para funções e estruturas de Platinum.
- [Pokemon-PC/pokeplatinum-pc](https://github.com/Pokemon-PC/pokeplatinum-pc): referência de port nativo da quarta geração.

## Testes locais

```sh
cc -std=c11 -Wall -Wextra -Werror -Iruntime runtime/ui.c tests/test_ui.c -o test_ui
./test_ui
cc -std=gnu11 -Wall -Wextra -Werror -Iruntime -Ithird_party/eidos/sdk -Ithird_party/eidos/engine/g3d runtime/quality.c runtime/camera.c tests/test_runtime_options.c -o test_runtime_options
./test_runtime_options
cc -std=gnu11 -Wall -Wextra -Werror $(pkg-config --cflags sdl2) -Iruntime runtime/bindings.c tests/test_bindings.c $(pkg-config --libs sdl2) -o test_bindings
./test_bindings
```

Os testes sintéticos validam composição e presets; eles não substituem o teste visual do jogo com uma ROM fornecida localmente.

## Limites atuais do port

- O 3D foi conferido visualmente no quarto, na casa e em Twinleaf Town; não há comparação pixel a pixel concluída com um console.
- O ARM7 não é executado; som, save, energia e parte da comunicação de hardware ainda têm implementações provisórias.
- Não há relógio de ciclos completo; os VBlanks durante carregamentos usam estimativas.
- Batalhas e a cobertura de mapas além da primeira cidade ainda precisam de validação.
