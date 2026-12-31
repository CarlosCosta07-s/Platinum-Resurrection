# Platinum-Resurrection

Port nativo para PC de Pokémon Platinum por **recompilação estática**: o código
ARM do cartucho é traduzido para C e compilado para o computador.

> **Ainda não é jogável: não há imagem, som nem controle.** O código do jogo já
> roda nativo sem janela, pela abertura, por mais de 15 mil quadros simulados.

Projeto de fã, sem vínculo com Nintendo, Game Freak, Creatures ou The Pokémon
Company. Este repositório não contém ROM, arquivos do jogo nem código gerado a
partir deles: você fornece sua própria cópia e tudo é gerado na sua máquina.

## O que funciona

| Etapa | Estado |
|---|---|
| Extrair ARM9, ITCM, DTCM, ARM7 e 122 overlays da ROM | pronto |
| Recompilar ARM9 e overlays para C, guiado pelos símbolos do pret | pronto: 34 mil funções, 5 instruções não reconhecidas |
| Teste contra CPU emulada | instruções e funções do jogo sem diferenças |
| Boot sem janela: threads, VBlank, arquivos, overlays, abertura | pronto: mais de 1.900 funções diferentes executadas |
| Vídeo 2D e 3D, som, botões, toque, save | falta |

### O que ainda é de mentira no boot

O ARM7 não é executado. Energia, toque, chip de save, Wi-Fi e som respondem
com valores fixos (`runtime/hle.c`), e os comandos 3D são descartados. Passar
por uma tela no boot não prova que ela esteja correta: nada é desenhado ainda.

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

`PLAT_TRACE=1` lista cada função na primeira vez em que é executada.

## Estrutura

- `tools/` extração da ROM, símbolos, compilação e boot
- `recompiler/` tradutor ARM/Thumb para C
- `runtime/` CPU, despachante, memória e partes nativas do sistema
- `tests/` comparação com o emulador Unicorn
- `docs/plano.md` próximos passos

Todo o trabalho fica no branch `main`.
