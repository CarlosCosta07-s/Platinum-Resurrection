# Platinum-Resurrection

Port nativo para PC de Pokémon Platinum por **recompilação estática**: o código
ARM do cartucho é traduzido para C e compilado para o computador.

> **Ainda incompleto: sem som.** O armazenamento nativo está ligado às rotinas de save, mas a gravação e a reabertura ainda precisam de validação funcional com uma ROM local. O menu de pausa e menus simples baseados em `Menu` já recebem uma camada visual nativa; listas roláveis, diálogos e aplicações maiores serão migrados por etapas. O jogo abre em uma janela e o mapa aparece em 3D: dá para andar pela casa e pela primeira cidade e conversar com os personagens. Batalhas ainda não foram testadas.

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
| Janela, teclado, mouse e controle (Windows e Linux) | pronto |
| 3D (FIFO GX, registradores, texturas e rasterizador de software) | pronto no quarto, na casa e na primeira cidade; modo 2x disponível |
| Som | falta |
| Armazenamento nativo | 4 slots manuais + autosave independente; leitura/gravação ligada às rotinas de save do jogo |\n| Menu nativo de saves | seletor de slot no início, estados de cada slot e status do autosave separado |
| Menus nativos | pausa e menus simples de escolha; conteúdo/cursor lidos da memória do jogo, sem substituir a lógica original |


### Modo widescreen, câmera e qualidade gráfica

O modo de uma tela agora usa o campo de visão do motor GX para ampliar a cena horizontalmente a 16:9. O mundo ocupa a janela panorâmica inteira, sem esticar personagens ou depender de uma cópia desfocada para completar as laterais. A tela inferior continua em um painel flutuante com toque convertido para as coordenadas DS. Quando o menu de pausa ou um menu simples está ativo, esse painel aumenta para dar mais espaço à interface e continua mostrando o mundo do jogo ao fundo.

- **F10:** alterna entre o layout DS e o widescreen.
- **F9:** alterna entre três enquadramentos widescreen: padrão, mais aberto e mais aproximado.
- **F7:** alterna a resolução interna do 3D entre nativa e 2x. A opção 2x rasteriza quatro vezes mais pixels e pode reduzir a velocidade em CPUs mais fracas.
- **F8:** alterna entre filtragem de pixels nítida (nearest) e suave (linear).
- **Controle:** suporte SDL GameController para direcional, analógico esquerdo, botões, Start/Back e ombros.

O modo de duas telas e a resolução 3D nativa continuam sendo as opções de compatibilidade e desempenho. O enquadramento ampliado ainda precisa de validação em mapas com limites próximos: o carregamento de blocos além da área normal do jogo não foi expandido nesta etapa. A camada de menus também observa `Menu_ProcessInput` e `Menu_ProcessInputWithSound`: ela lê a janela, as linhas/colunas, a lista de textos e o cursor das estruturas `Menu` e `StringList` do jogo. A camada redesenha a apresentação, mas não trata entrada nem executa ações. Listas roláveis (`ListMenu`), diálogos de texto e aplicações maiores ainda serão migrados gradualmente.

### O que ainda é de mentira

O ARM7 não é executado. Energia, chip de save, Wi-Fi e som respondem com
valores fixos (`runtime/hle.c`). O caminho 3D usa um mecanismo de hardware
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
`PLAT_LAYOUT=single` inicia no modo de uma tela; o painel inferior cresce enquanto o menu de pausa está aberto; `PLAT_3D_SCALE=2` inicia com
3D em 2x; `PLAT_CAMERA=wide|relaxed|close` escolhe o enquadramento inicial;
`PLAT_FILTER=linear` inicia com filtragem suave; `PLAT_SAVE_DIR=pasta` substitui a pasta padrão dos saves; `PLAT_SAVE_SLOT=1..4` define o slot inicialmente selecionado no menu de saves (padrão: 1); `PLAT_TRACE=1` lista as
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
- `runtime/` CPU, despachante, memória e integração do hardware 3D
- `runtime/ui.c`, `runtime/ui.h` composição widescreen e painel flutuante
- `runtime/save_store.c`, `runtime/save_store.h` armazenamento versionado, slots independentes, integridade CRC32 e recuperação por backup
- `runtime/save_compat.c`, `runtime/save_compat.h` ponte para as rotinas de save do jogo, sem emular o chip Flash do DS
- `runtime/native_menu.c`, `runtime/native_menu.h` substituição visual do menu de pausa e de menus simples baseada nas estruturas reais do jogo
- `runtime/camera.c`, `runtime/quality.c`, `runtime/profiler.c` câmera, escala 3D e medição de fases
- `third_party/eidos/` compositor 2D e mecanismo 3D de software do eidos
- `tests/` comparação com Unicorn, teste sintético do 3D e testes do compositor/câmera
- `tools/check_3d_assets.py` valida os modelos/texturas da ROM local
- `docs/plano.md` próximos passos

Todo o trabalho fica no branch `main`.
