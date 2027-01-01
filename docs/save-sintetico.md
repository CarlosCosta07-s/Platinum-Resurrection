# Save sintético para testes

## O que este arquivo prepara

O gerador `tools/create_synthetic_save.py` cria um slot no formato nativo do Platinum Resurrection (`PRSV`) com uma imagem de Flash de **512 KiB** inteiramente apagada (`0xFF`).

Esse estado é intencional: quando o jogo lê a imagem, as verificações originais de Pokémon Platinum não encontram blocos de save válidos e seguem o fluxo de inicialização de uma partida nova (`SaveData_Clear` e os inicializadores da tabela de save). Assim, não precisamos inventar offsets internos, checksums de blocos ou dados de estruturas do jogo.

**Limite importante:** este fixture não é uma partida avançada. Não contém treinador criado, Pokémon na equipe, insígnias, itens desbloqueados ou progresso de história. É apropriado para testar a abertura do slot, leitura da Flash apagada, inicialização original de dados e o primeiro fluxo de partida nova. Não deve ser apresentado como um save de jogo concluído.

## Gerar

Na raiz do repositório, com Python 3:

```sh
python tools/create_synthetic_save.py
```

O arquivo será criado em:

```
build/test-saves/slot_1.prsave
```

O script valida o cabeçalho PRSV, a versão, o identificador do slot, o tamanho de 512 KiB e os CRC32 do cabeçalho e do payload antes de gravar. A saída fica sob `build/`, que já é ignorada pelo Git.

Para gerar outro slot:

```sh
python tools/create_synthetic_save.py --slot 2
python tools/create_synthetic_save.py --slot autosave
```

O gerador não substitui arquivos existentes por padrão. Use `--overwrite` somente quando tiver certeza de que o destino contém um fixture descartável:

```sh
python tools/create_synthetic_save.py --overwrite
```

## Executar com o fixture

Linux:

```sh
PLAT_SAVE_DIR=build/test-saves ./build/linux/platinum /caminho/para/sua_rom.nds
```

Windows PowerShell:

```powershell
$env:PLAT_SAVE_DIR = "build/test-saves"
.\build\windows\platinum.exe "C:\caminho\para\sua_rom.nds"
```

O jogo deverá tratar o conteúdo como Flash sem partida salva e seguir o fluxo de nova partida. O primeiro save feito dentro do jogo substituirá o estado apagado por dados escritos pelas próprias rotinas originais de Pokémon Platinum.

## Orientação para testes do runtime

1. Use sempre `build/test-saves` como diretório isolado, sem apontar `PLAT_SAVE_DIR` para a pasta de saves pessoais.
2. Confirme primeiro que o slot é aberto e que a carga dos 512 KiB retorna bytes `0xFF`.
3. Teste o fluxo de nova partida e avance manualmente/scriptadamente até existir um ponto de jogo que possa ser salvo.
4. Depois de salvar dentro do jogo, preserve uma cópia desse slot gerado pelo jogo como fixture de progressão. Não tente fabricar manualmente os blocos NORMAL/BOXES ou os footers internos sem usar as definições e inicializadores de Pokémon Platinum.
5. Ao reportar resultados, diferencie testes do contêiner PRSV, testes de inicialização de nova partida e testes de mecânicas que exigem progresso salvo.

Nenhuma ROM, arquivo de jogo, recurso extraído ou save de terceiros é incluído neste repositório.
