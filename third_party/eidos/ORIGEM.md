# Código do eidos

O compositor 2D e o mecanismo 3D em `engine/` foram copiados sem alteração de
https://github.com/Project-Holon/eidos, commit
`7da583c647c7829f5937aca14a4373aa8e281648`, sob GPLv3 (ver `LICENSE` na raiz).
O mecanismo 3D incluído é `engine/g3d/{g3d.h,hw3d.h,hw3d.c,gx.c,mtx.c,
raster.c,light.c,texture.c}`. `sdk/dsmem_ext.h` é a inclusão de compatibilidade
do mesmo commit. A integração com a memória e o ciclo de quadros do Platinum
Resurrection está em `runtime/`; `runtime/vram.c` adapta também o mapeamento
de `sdk/dsmem.c` do mesmo commit.
