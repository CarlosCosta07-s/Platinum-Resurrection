# Platinum-Resurrection

Port nativo para PC de Pokémon Platinum por **recompilação estática**: o código
ARM do cartucho é traduzido para C e compilado para o computador.

> **Ainda não é jogável.** Hoje o projeto recompila o código; falta o runtime
> que substitui o hardware do DS (vídeo, 3D, som, toque, save).

Projeto de fã, sem vínculo com Nintendo, Game Freak, Creatures ou The Pokémon
Company. Este repositório não contém ROM, arquivos do jogo nem código gerado a
partir deles: você fornece sua própria cópia e tudo é gerado na sua máquina.

## O que funciona

| Etapa | Estado |
|---|---|
| Extrair ARM9, ITCM, DTCM, ARM7 e 122 overlays da ROM (com descompressão BLZ) | pronto |
| Recompilar ARM9 e overlays (ARM e Thumb) para C | pronto: 27.577 funções (inclui possíveis falsos positivos da busca por ponteiros) |
| Compilar todo o C gerado em uma biblioteca | pronto |
| Teste contra CPU emulada | 9.514 instruções e 793 funções do jogo, 0 diferenças |
| Despachante de funções e troca de overlays | escrito, ainda não exercitado com o jogo |
| Memória, interrupções, threads, ARM7, vídeo 2D/3D, som, entrada, save | falta |

Limites conhecidos: 27 palavras alcançadas pela análise não são instruções
reconhecidas (provavelmente dados); o teste não cobre instruções que dependem do
hardware (CP15, MRS/MSR, SWI).

## Como usar (Linux ou WSL)

Precisa de Python 3.10+, GCC e a ROM **Pokémon Platinum USA Rev 1**
(SHA-1 `0862ec35b24de5c7e2dcb88c9eea0873110d755c`).

```sh
python3 tools/extract_rom.py "sua_rom.nds" -o extract
python3 recompiler/recompile.py extract -o generated
./tools/build_check.sh          # alguns minutos; gera build/libplatinum_arm9.a

pip install unicorn             # só para os testes
python3 tests/test_diff.py --extract extract
```

## Estrutura

- `tools/` extração da ROM e verificação de compilação
- `recompiler/` tradutor ARM/Thumb para C
- `runtime/` estado da CPU e despachante
- `tests/` comparação com o emulador Unicorn
- `docs/plano.md` próximos passos

Todo o trabalho fica no branch `main`.
