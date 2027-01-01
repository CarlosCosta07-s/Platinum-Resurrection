# Código do eidos

O compositor 2D e o mecanismo 3D em `engine/` foram copiados sem alteração de
https://github.com/Project-Holon/eidos, commit
`7da583c647c7829f5937aca14a4373aa8e281648`, sob GPLv3 (ver `LICENSE` na raiz).
O mecanismo 3D incluído é `engine/g3d/{g3d.h,hw3d.h,hw3d.c,gx.c,mtx.c,
raster.c,light.c,texture.c}`. `sdk/dsmem_ext.h` é a inclusão de compatibilidade
do mesmo commit. A integração com a memória e o ciclo de quadros do Platinum
Resurrection está em `runtime/`; `runtime/vram.c` adapta também o mapeamento
de `sdk/dsmem.c` do mesmo commit.

## Som

Do commit `40072fc73b2b47a8f78f686cd692fa489c64ba83`: `sdk/arm7/{snd_seq.c,
snd_seq.h,snd_hw.c,snd_hw.h}` e `engine/audio/{audio.h,swav.c}` (GPLv3). Única
mudança: em `snd_seq.c`, `resolve_wave` aceita ondas carregadas uma a uma (a
tabela da SWAR guarda um endereço do DS). `runtime/sound.c` é uma adaptação de
`sdk/arm7/snd_driver.c` do mesmo commit para os endereços de 32 bits do jogo.
