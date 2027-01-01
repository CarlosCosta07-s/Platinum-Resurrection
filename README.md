# Platinum-Resurrection

Port nativo para PC de Pokémon Platinum por **recompilação estática**: o código
ARM do cartucho é traduzido para C e compilado para o computador.

> **Ainda incompleto: sem áudio reproduzido.** A pilha de áudio já valida SDAT, lê SWAR/SWAV, decodifica PCM8/PCM16/IMA-ADPCM, executa tracks SSEQ por ticks, resolve regiões de instrumentos SBNK e mistura até 16 vozes com pitch, pan e envelopes. Ainda falta conectar os comandos PXI reais do jogo à saída SDL2. O armazenamento nativo está ligado às rotinas de save, mas a gravação e a reabertura ainda precisam de validação funcional com uma ROM local. A interface de pausa foi reimaginada como um painel de navegação com área de conteúdo e Save Center integrado; menus simples de escolha usam a mesma identidade. Listas roláveis já têm observação/renderização nativa e a Bolsa recebeu sua primeira interface própria, mantendo a arte animada original da mochila. O painel inferior de descrição ainda usa a apresentação original, e equipe, batalha e outras aplicações continuam em migração. O jogo abre em uma janela e o mapa aparece em 3D: dá para andar pela casa e pela primeira cidade e conversar com os personagens. Batalhas ainda não foram testadas.

Projeto de fã, sem vínculo com Nintendo, Game Freak, Creatures ou The Pokémon
Company. Este repositório não contém ROM, arquivos do jogo nem código gerado a
partir deles: você fornece sua própria cópia e tudo é gerado na sua máquina.

## O que funciona

| Etapa | Estado |
|---|---|
| Extrair ARM9, ITCM, DTCM, ARM7 e 122 overlays da ROM | pronto |
| Recompilar ARM9 e overlays para C, guiado pelos símbolos do pret | pronto: 34 mil funções, 5 instruções não reconhecidas |
| Teste contra CPU emulada | instruções e funções do jogo sem diferenças |
| Boot: threads, VBlank, arquivos, overlays | pronto |
| Imagem 2D (compositor do eidos) | pronto |
| Janela, teclado, mouse e controle (Windows e Linux) | pronto; remapeamento de teclado e gamepad com persistência |
| 3D (FIFO GX, registradores, texturas e rasterizador de software) | pronto no quarto, na casa e na primeira cidade; modo 2x disponível |
| Áudio | leitores SDAT/SWAR/SWAV, decodificadores PCM8/PCM16/IMA-ADPCM e parser SSEQ e resolvedor SBNK; player SSEQ em tempo real, PXI e saída SDL2 pendentes |
| Armazenamento nativo | 4 slots manuais + checkpoint automático após gravações bem-sucedidas; restauração do autosave disponível pela API interna |
| Save Center | 4 slots manuais, autosave restaurável para slot manual, gerenciamento e exclusão confirmada |
| Menus nativos | painel de pausa, Save Center, diálogos simples e listas roláveis; primeira interface própria da Bolsa; lógica e callbacks preservados |


### Modo de tela única (padrão)

Segue a ideia do modo de uma tela do [eidos](https://github.com/Project-Holon/eidos): uma imagem só, com a interface redesenhada por cima do jogo (quadro 1280x720, fonte Nunito, licença OFL em `third_party/nunito`).

- **No campo**, o mundo ocupa a janela inteira. A tela de toque abre com **C** ou o gatilho esquerdo.
- **Fora do campo** e em telas ainda não redesenhadas, as duas telas ficam lado a lado, em escala inteira e sem sobreposição.
- **Toque no gamepad:** o analógico direito move um cursor e o gatilho direito toca.
- **Já redesenhados:** tela de título, menu principal (cartão Continue com o save), ficha do treinador, caixa de diálogo do campo, quadro de dados do save, menu de pausa e Bolsa (vistos no jogo), menus de escolha e listas.
- **Opções para PC:** substituem a tela de opções do jogo (abas Game, Video, Comfort e Controls), funcionam com teclado, controle e mouse e abrem também com **F1** ou o clique do analógico esquerdo. A aba Video inclui a escolha persistente entre tela única widescreen e duas telas clássicas do DS; As preferências gerais ficam em `settings.cfg`; os vínculos de teclado e gamepad ficam separados em `controls.cfg`, na mesma pasta de dados. Na aba Controls, selecione uma ação, escolha a coluna de teclado ou gamepad e pressione **A** para capturar o novo vínculo; **Esc** cancela a captura. As atribuições duplicadas são trocadas automaticamente, e os atalhos globais são reservados. A aba Comfort também oferece corrida automática segura no campo, zonas mortas dos dois analógicos e velocidade do cursor de toque configuráveis. O controle A também tem um buffer curto de interação no campo: um toque feito durante o fim de um passo é reapresentado por alguns quadros; `PLAT_INTERACT_BUFFER=0` desativa esse comportamento. `PLAT_EVENT_TRACE=1` registra o início e a conclusão dos scripts de campo observados, incluindo a origem (entrada do jogador, tabela por quadro ou sistema automático) e o tipo identificado no fluxo original: objeto/NPC, placa, evento de coordenada, evento de fundo, árvore de mel, comportamento do tile, móvel da Villa ou atualização de passo. A classificação usa pontos de chamada/retorno do código original e permanece como diagnóstico; categorias sem símbolo disponível aparecem como genéricas. Também mostra os bits de entrada A/teclas usados naquele ciclo. `PLAT_MAP_TRACE=1` registra as mudanças de mapa e os retornos ao mesmo mapa, incluindo destino, warp, tipo de carregamento e duração observada. Uma tecla A mantida durante uma transição não dispara uma interação no mapa seguinte; é necessário soltá-la para rearmar o botão. Os valores padrão preservam a sensibilidade anterior.
- **Turbo:** **Tab** ou o clique do analógico direito (2x, 3x, 4x ou sem limite).
- **Arte original:** os ícones do menu e dos itens são lidos da sua ROM em tempo de execução (`runtime/assets.c`); nenhum é gravado no projeto.
- **Organização:** como no eidos, cada tela é uma "receita" em `runtime/hud/`, sobre um kit comum (`kit.c`).
- **Falta:** batalha, diálogos fora do campo e placas, botões de toque, equipe, resumo, Pokédex, PC, lojas e a tela inicial de saves. O cartão Continue ainda não mostra a equipe.

`PLAT_LAYOUT=dual` inicia com as duas telas do DS e prevalece sobre a preferência salva em `settings.cfg` durante essa execução.

- **F10:** alterna entre o layout DS e o widescreen e salva a preferência em `settings.cfg`.
- **F9:** alterna entre três enquadramentos widescreen: padrão, mais aberto e mais aproximado.
- **F7:** alterna a resolução interna do 3D entre nativa e 2x. A opção 2x rasteriza quatro vezes mais pixels e pode reduzir a velocidade em CPUs mais fracas.
- **F8:** alterna entre filtragem de pixels nítida (nearest) e suave (linear).
- **Controle:** suporte SDL GameController para direcional, analógico esquerdo, botões, Start/Back e ombros.

No Save Center, a aba Manage permite restaurar o último autosave para o slot manual selecionado (R no teclado ou RB no controle), sempre com confirmação explícita; a restauração não apaga o arquivo de autosave.

O modo de duas telas e a resolução 3D nativa continuam sendo as opções de compatibilidade e desempenho. O enquadramento ampliado ainda precisa de validação em mapas com limites próximos: o carregamento de blocos além da área normal do jogo não foi expandido nesta etapa. O painel de pausa foi redesenhado como um centro de navegação com duas áreas: categorias à esquerda e conteúdo contextual à direita. Ao destacar **Save**, o conteúdo apresenta os quatro slots manuais, o slot ativo e o estado separado do autosave. A ação de salvar continua usando o fluxo original do jogo, que persiste no slot ativo; a troca de slot é feita no Save Center de inicialização, antes de carregar os dados em memória.

Os menus simples observados por `Menu_ProcessInput` e `Menu_ProcessInputWithSound` também recebem a nova moldura e o novo destaque de seleção. A família `ListMenu` usa uma camada própria para listas roláveis e preserva rolagem, cursor, cabeçalhos e callbacks originais.

A Bolsa agora é identificada pelo `BagController` recebido em `ListMenuTemplate.parent`. A nova apresentação redesenha as abas dos bolsos realmente acessíveis, a lista superior e o seletor da tela inferior. Os botões inferiores mantêm os centros das áreas de toque originais. A lista usa os `BagItem` ativos, preserva números de TMs/HMs e berries e respeita as exceções de HM e itens-chave; a seleção continua sendo processada pelo código original. Os botões inferiores ocupam os mesmos centros de toque de Platinum. A arte animada original da mochila fica intacta e a área inferior de descrição/ícone ainda é mantida nesta etapa. Na decompilação de Platinum, essa mochila é carregada como sprite 2D de aparência tridimensional (arquivos NCGR/NCER/NANR), não como um modelo 3D independente.

A interface ainda precisa de inspeção visual com ROM real e de uma segunda etapa para redesenhar a área de descrição sem perder textos de itens e estatísticas de TM/HM. Equipe, batalha e outras aplicações continuam exigindo tratamento individual.

### O que ainda é de mentira

O ARM7 não é executado. Energia, chip de save e Wi-Fi ainda têm respostas provisórias (`runtime/hle.c`). O áudio ainda não é reproduzido: a conclusão dos comandos PXI continua simulada até a implementação do driver nativo. O caminho 3D usa um mecanismo de hardware
virtual e rasterização de software; a imagem ainda não foi comparada pixel a
pixel com um console, e alguns efeitos continuam aproximados ou não suportados.
As telas 2D também não foram comparadas pixel a pixel com um console.

## Como compilar

Precisa da ROM **Pokémon Platinum USA Rev 1**
(SHA-1 `0862ec35b24de5c7e2dcb88c9eea0873110d755c`). A compilação leva alguns
minutos; o `tools/build.py` baixa os símbolos do
[pret](https://github.com/pret/pokeplatinum) na primeira vez.

### Windows

1. Instale o [MSYS2](https://www.msys2.org/) e abra o terminal **MSYS2 UCRT64**.
2. Instale as ferramentas:

   ```sh
   pacman -S git mingw-w64-ucrt-x86_64-{gcc,python,SDL2,pkgconf}
   ```

3. Baixe e compile (troque o caminho da ROM; no MSYS2, `C:\\` é `/c/`):

   ```sh
   git clone https://github.com/CarlosCosta07-s/Platinum-Resurrection
   cd Platinum-Resurrection
   python tools/build.py /c/Jogos/platinum.nds
   ```

O resultado é `build/windows/platinum.exe`. Esse caminho no próprio Windows
ainda não foi testado; o testado é a compilação cruzada no Linux
(`--windows pasta-do-SDL2-mingw`), com o `.exe` rodando no Wine.

### Linux

```sh
sudo apt install git gcc python3 pkg-config libsdl2-dev
python3 tools/build.py sua_rom.nds          # gera build/linux/platinum
```

## Como jogar

Coloque a ROM ao lado do programa com o nome `platinum.nds`, ou arraste a ROM
sobre o programa.

| DS | Teclado |
|---|---|
| Direcional | Setas |
| A / B | X / Z |
| X / Y | S / A |
| L / R | Q / W |
| Start / Select | Enter / Backspace ou Shift direito |
| Tela de toque | Clique do mouse na tela de baixo ou no painel flutuante |
| Alternar layout | F10 |
| Acelerar | Segurar Tab |
| Resolução 3D e filtro | F7 / F8 |
| Preset de câmera widescreen | F9 |
| Tela cheia | F11 |

Se o jogo parar em algo que o port não suporta, ele grava `platinum-erro.txt`.

## Testes e diagnóstico

## Fixture de save sintético

Para testar o armazenamento e o fluxo original de inicialização de uma partida nova, gere um slot PRSV local com `python tools/create_synthetic_save.py`. O fixture não contém progresso, equipe ou insígnias e não é versionado. Instruções e limites: [docs/save-sintetico.md](docs/save-sintetico.md).


```sh
pip install unicorn
python3 tests/test_diff.py --extract extract
python3 tools/check_3d_assets.py sua_rom.nds
cc -std=c11 -Wall -Wextra -Werror -Iruntime runtime/ui.c tests/test_ui.c -o test_ui
./test_ui
cc -std=gnu11 -Wall -Wextra -Werror -Iruntime runtime/save_store.c tests/test_save_store.c -o test_save_store
./test_save_store
cc -std=gnu11 -Wall -Wextra -Werror -Iruntime -Ithird_party/eidos/sdk -Ithird_party/eidos/engine/g3d runtime/quality.c runtime/camera.c tests/test_runtime_options.c -o test_runtime_options
./test_runtime_options
```

`check_3d_assets.py` lê a ROM sem extrair nem copiar seu conteúdo: valida a
estrutura dos arquivos NitroFS/NARC e dos contêineres 3D BMD0/BTX0. O GitHub
Actions compila o runtime, executa o teste sintético ligado à memória e à VRAM
reais do runtime e roda os testes de câmera, qualidade gráfica e composição.
O teste 3D verifica geometria e textura PAL16 pelas três rotas: stores
recompilados (`mem_w32`), stores por ponteiro DS e DMA para a FIFO GX. Ele
confirma o framebuffer e a saída colorida, mas não substitui a validação visual
do mapa real com a ROM.

Variáveis de ambiente: `PLAT_HEADLESS=1` roda sem janela (o argumento numérico
limita os desvios); `PLAT_SHOTS=pasta` e `PLAT_EVERY=n` gravam as telas em PNG;
`PLAT_KEYS="6300:START,7000:A,9000:T128/82"` aperta botões e toca por quadro;
`PLAT_LAYOUT=dual` inicia no modo de duas telas; `PLAT_3D_SCALE=2` inicia com
3D em 2x; `PLAT_CAMERA=wide|relaxed|close` escolhe o enquadramento inicial;
`PLAT_FILTER=linear` inicia com filtragem suave; `PLAT_SAVE_DIR=pasta` substitui a pasta padrão dos saves; `PLAT_SAVE_SLOT=1..4` define o slot inicialmente selecionado no Save Center (padrão: 1); `PLAT_TRACE=1` lista as
funções executadas; `PLAT_FPS=1` mostra a velocidade.

Para medir as fases do runtime, use `PLAT_PROFILE=1`. O programa mostra, a cada
120 quadros, a média e o pico por quadro de CPU de jogo, GX, geometria,
rasterização, composição 2D, interface, apresentação e espera. Ajuste a janela
com `PLAT_PROFILE_EVERY=240` (o padrão é 120). A medição fica desligada por
padrão e não altera o comportamento gráfico.

## Licença

GPLv3 (ver `LICENSE`), porque o port incorpora código do
[eidos](https://github.com/Project-Holon/eidos). A licença não dá direito algum
sobre o jogo. Não distribua o executável compilado: ele contém o código do jogo.

## Estrutura

- `tools/` extração da ROM, símbolos e compilação
- `recompiler/` tradutor ARM/Thumb para C
- `runtime/` CPU, despachante, memória, integração do hardware 3D e áudio nativo em desenvolvimento
- `runtime/ui.c`, `runtime/ui.h` composição widescreen e painel flutuante
- `runtime/save_store.c`, `runtime/save_store.h` armazenamento versionado, slots independentes, integridade CRC32 e recuperação por backup
- `runtime/save_menu.c`, `runtime/save_menu.h` Save Center inicial com seleção, gerenciamento e exclusão confirmada de slots manuais
- `runtime/save_compat.c`, `runtime/save_compat.h` ponte para as rotinas de save do jogo, sem emular o chip Flash do DS
- `runtime/native_menu.c`, `runtime/native_menu.h` painel de pausa reimaginado, Save Center contextual, menus simples/listas e primeira camada visual da Bolsa
- `runtime/audio_data.h`, `runtime/audio_sdat.c`, `runtime/audio_wave.c` leitura SDAT/SWAR/SWAV e decodificação de amostras
- `runtime/audio_assets.c`, `runtime/audio_assets.h` carregamento dos recursos de áudio da ROM
- `runtime/audio_sseq.c`, `runtime/audio_sseq.h` leitura de cabeçalho, divisão de tracks e decodificação de eventos SSEQ
- `runtime/audio_player.c`, `runtime/audio_player.h` execução temporizada de tracks e fila limitada de notas
- `runtime/audio_bank.c`, `runtime/audio_bank.h` leitura de instrumentos SBNK e seleção de regiões por nota
- `runtime/audio_mixer.c`, `runtime/audio_mixer.h` mixer de 16 vozes com pitch, pan, volume e envelopes
- `runtime/camera.c`, `runtime/quality.c`, `runtime/profiler.c` câmera, escala 3D e medição de fases
- `runtime/bindings.c`, `runtime/bindings.h` remapeamento persistente dos 12 comandos DS para teclado e gamepad
- `third_party/eidos/` compositor 2D e mecanismo 3D de software do eidos
- `tests/` comparação com Unicorn, teste sintético do 3D, compositor/câmera, opções e remapeamento de controles
- `tools/check_3d_assets.py` valida os modelos/texturas da ROM local
- `docs/plano.md` próximos passos

Todo o trabalho fica no branch `main`.
