# Platinum-Resurrection

Port nativo para PC de Pokémon Platinum por **recompilação estática**: o código
ARM do cartucho é traduzido para C e compilado para o computador.

> **Ainda incompleto: sem som nem save.** O jogo abre em uma janela e o mapa
> aparece em 3D: dá para andar pela casa e pela primeira cidade e conversar com
> os personagens. Feche o jogo e o progresso se perde. Batalhas ainda não foram
> testadas.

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
| Janela, teclado e mouse (Windows e Linux) | pronto |
| 3D (FIFO GX, registradores, texturas e rasterizador de software) | pronto no quarto, na casa e na primeira cidade |
| Som, save | falta |


### Modo de uma tela (experimental)

A primeira etapa do modo unificado está integrada ao compositor de vídeo. Ela apresenta a tela superior como área principal em uma janela 16:9, mantém a proporção 4:3 do cenário e usa uma cópia escurecida da própria cena para preencher as laterais. A tela inferior fica em um painel flutuante, e os cliques nesse painel são convertidos para as coordenadas de toque originais do DS.

- **F10:** alterna entre o layout tradicional de duas telas e o modo de uma tela.
- **`PLAT_LAYOUT=single`:** inicia diretamente no modo de uma tela.
- **`PLAT_LAYOUT=ds`:** inicia no layout tradicional.

Este é somente o primeiro estágio da mecânica: o painel ainda mostra a tela inferior original do jogo. Os menus redesenhados, a identificação de cenas específicas de Platinum e a ampliação real do campo de visão 3D ainda precisam ser implementados. O modo tradicional permanece disponível como fallback.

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

3. Baixe e compile (troque o caminho da ROM; no MSYS2, `C:\` é `/c/`):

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
| Tela cheia | F11 |

Se o jogo parar em algo que o port não suporta, ele grava `platinum-erro.txt`.

## Testes e diagnóstico

```sh
pip install unicorn
python3 tests/test_diff.py --extract extract
python3 tools/check_3d_assets.py sua_rom.nds
cc -std=c11 -Wall -Wextra -Werror -Iruntime runtime/ui.c tests/test_ui.c -o test_ui
./test_ui
```

`check_3d_assets.py` lê a ROM sem extrair nem copiar seu conteúdo: valida a
estrutura dos arquivos NitroFS/NARC e dos contêineres 3D BMD0/BTX0. O GitHub
Actions também compila e executa um teste sintético ligado à memória e à VRAM
reais do runtime. Ele verifica geometria e textura PAL16 pelas três rotas:
stores recompilados (`mem_w32`), stores por ponteiro DS e DMA para a FIFO GX.
O teste confirma o framebuffer e a saída colorida, mas não substitui a validação
visual do mapa real com a ROM.

Variáveis de ambiente: `PLAT_HEADLESS=1` roda sem janela (o argumento numérico
limita os desvios); `PLAT_SHOTS=pasta` e `PLAT_EVERY=n` gravam as telas em PNG;
`PLAT_KEYS="6300:START,7000:A,9000:T128/82"` aperta botões e toca por quadro; `PLAT_LAYOUT=single` inicia no modo de uma tela;
`PLAT_TRACE=1` lista as funções executadas; `PLAT_FPS=1` mostra a velocidade.

## Licença

GPLv3 (ver `LICENSE`), porque o port incorpora código do
[eidos](https://github.com/Project-Holon/eidos). A licença não dá direito algum
sobre o jogo. Não distribua o executável compilado: ele contém o código do jogo.

## Estrutura

- `tools/` extração da ROM, símbolos e compilação
- `recompiler/` tradutor ARM/Thumb para C
- `runtime/` CPU, despachante, memória e integração do hardware 3D
- `runtime/ui.c`, `runtime/ui.h` compositor inicial do modo de uma tela
- `third_party/eidos/` compositor 2D e mecanismo 3D de software do eidos
- `tests/` comparação com Unicorn e teste sintético do hardware 3D
- `tools/check_3d_assets.py` valida os modelos/texturas da ROM local
- `docs/plano.md` próximos passos

Todo o trabalho fica no branch `main`.
