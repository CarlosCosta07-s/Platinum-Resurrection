# Plano

## Próximos passos

1. **Imagem 2D**: ligar o `engine/g2d` do
   [eidos](https://github.com/Project-Holon/eidos) à VRAM e aos registradores
   que o jogo já preenche, incluindo o mapeamento dos bancos de VRAM, e salvar
   quadros em arquivo. O eidos é GPLv3: ao incorporar esse código, este
   repositório precisa adotar a mesma licença.
2. **Janela e entrada** (SDL): botões e toque.
3. **3D** (`engine/g3d`), **save** e **som**.

## Sobre o eidos como base

O eidos não faz recompilação estática. Ele compila a decompilação de Pokémon
Black/White (aletheia) e substitui o hardware do DS. O que serve aqui é a camada
de hardware, não o código do jogo.

## Projetos que já existem (vistos em 30/12/2026, não testados aqui)

- [sohamb117/gen4recomp](https://github.com/sohamb117/gen4recomp): declara
  suporte a Platinum USA Rev 1; compila a decompilação pret via WebAssembly.
- [Pokemon-PC/pokeplatinum-pc](https://github.com/Pokemon-PC/pokeplatinum-pc):
  port nativo da decompilação pret.
- [pret/pokeplatinum](https://github.com/pret/pokeplatinum): a decompilação;
  útil como referência de nomes de funções.
