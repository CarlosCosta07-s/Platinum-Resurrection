# Platinum-Resurrection

Port nativo para PC de Pokémon Platinum por **recompilação estática**: o código
ARM do cartucho é traduzido para C e compilado para o computador.

> **Ainda não é jogável: não há janela, som, 3D nem save.** O código do jogo já
> roda nativo, desenha as telas 2D em arquivos PNG e aceita botões e toques por
> roteiro: abertura, título e o começo da introdução do Professor Rowan.

Projeto de fã, sem vínculo com Nintendo, Game Freak, Creatures ou The Pokémon
Company. Este repositório não contém ROM, arquivos do jogo nem código gerado a
partir deles: você fornece sua própria cópia e tudo é gerado na sua máquina.

## O que funciona

| Etapa | Estado |
|---|---|
| Extrair ARM9, ITCM, DTCM, ARM7 e 122 overlays da ROM | pronto |
| Recompilar ARM9 e overlays para C, guiado pelos símbolos do pret | pronto: 34 mil funções, 5 instruções não reconhecidas |
| Teste contra CPU emulada | instruções e funções do jogo sem diferenças |
| Boot sem janela: threads, VBlank, arquivos, overlays | pronto |
| Imagem 2D (compositor do eidos), salva em PNG | pronto |
| Botões e toque | só por roteiro |
| Janela, 3D, som, save | falta |

### O que ainda é de mentira

O ARM7 não é executado. Energia, chip de save, Wi-Fi e som respondem com
valores fixos (`runtime/hle.c`), e os comandos 3D são descartados, então tudo o
que é 3D aparece preto. As telas 2D não foram comparadas pixel a pixel com um
console ou emulador.

## Como usar (Linux ou WSL)

Precisa de Python 3.10+, GCC, git e a ROM **Pokémon Platinum USA Rev 1**
(SHA-1 `0862ec35b24de5c7e2dcb88c9eea0873110d755c`).

```sh
git clone --depth 1 -b xmap https://github.com/pret/pokeplatinum pret-xmap
python3 tools/extract_rom.py "sua_rom.nds"
python3 tools/import_symbols.py pret-xmap/platinumus.xMAP
python3 recompiler/recompile.py extract -s extract/symbols.json -o generated
PLAT_ROM="sua_rom.nds" ./tools/boot.sh      # compila (alguns minutos) e executa

pip install unicorn                         # só para os testes
python3 tests/test_diff.py --extract extract
```

### Ver as telas e apertar botões

```sh
mkdir -p telas
PLAT_ROM="sua_rom.nds" PLAT_SHOTS=telas PLAT_EVERY=300 \
PLAT_KEYS="6300:START,7000:A,9000:T128/82" \
./build/platinum_boot extract generated/names.tsv 30000000
```

`PLAT_KEYS` é uma lista em ordem de `quadro:botão` (ou `quadro:Tx/y` para tocar
na tela de baixo). O último argumento limita quanto o programa roda.
`PLAT_TRACE=1` lista cada função na primeira vez em que é executada.

## Licença

GPLv3 (ver `LICENSE`), porque o port incorpora código do
[eidos](https://github.com/Project-Holon/eidos). A licença não dá direito algum
sobre o jogo. Não distribua o executável compilado: ele contém o código do jogo.

## Estrutura

- `tools/` extração da ROM, símbolos, compilação e boot
- `recompiler/` tradutor ARM/Thumb para C
- `runtime/` CPU, despachante, memória e partes nativas do sistema
- `third_party/eidos/` compositor 2D do eidos
- `tests/` comparação com o emulador Unicorn
- `docs/plano.md` próximos passos

Todo o trabalho fica no branch `main`.
