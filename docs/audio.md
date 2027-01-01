# Sistema de áudio nativo

## Objetivo

Implementar o áudio original de Pokémon Platinum em Windows e Linux, com código nativo em C. O Eidos é uma referência de separação entre recursos, sequenciamento, driver de som, mistura e saída do host; seus endereços e integração específicos de Black/White não são reutilizados como se fossem de Platinum.

O áudio não executará o ARM7 como uma segunda CPU. O runtime deverá interpretar nativamente as solicitações de som enviadas pelo jogo e reproduzir os recursos do SDAT fornecido pelo próprio usuário.

## Arquitetura prevista

1. **Recursos:** leitor validado de SDAT, tabelas SYMB/INFO/FAT e arquivos internos.
2. **Amostras e instrumentos:** SWAR/SWAV, SBNK, PCM8, PCM16 e IMA-ADPCM.
3. **Sequenciador:** interpretação SSEQ, tracks, eventos, temporização, notas e comandos de controle.
4. **Driver PXI nativo:** receber e interpretar as listas de comandos do subsistema de som que hoje são apenas reconhecidas pelo HLE.
5. **Mixer:** canais de voz, volume, pan, pitch, envelopes, loops e efeitos suportados por Platinum.
6. **Saída do host:** SDL2 em blocos pequenos e previsíveis, sem fazer o callback do dispositivo acessar a CPU do jogo.

## Estado implementado

- runtime/audio_sdat.c: validação de SDAT e leitura dos registros SEQ, BANK, WAVARC e PLAYER, além da tabela FAT.
- runtime/audio_wave.c: leitura SWAR/SWAV, decodificação PCM8, PCM16 e IMA-ADPCM e cálculo do ponto de loop.
- runtime/assets.c: leitura limitada e validada de arquivos NitroFS diretamente da ROM do usuário.
- runtime/audio_assets.c: inicialização do catálogo data/sound/pl_sound_data.sdat no carregamento da ROM.
- runtime/audio_sseq.c: validação do cabeçalho SSEQ, descoberta de tracks e decodificação tipada de eventos.
- runtime/audio_player.c: execução por ticks das tracks independentes, estado de patch/volume/pan/expression/transpose e fila limitada de eventos de nota.
- runtime/audio_bank.c: leitura SBNK e seleção de regiões de instrumentos PCM, PSG, kits de bateria e key splits.
- runtime/audio_mixer.c: mixer de 16 vozes com fase Q32.32, interpolação, ajuste de pitch, volume, pan e envelopes; renderização sem alocação.
- tests/test_audio_data.c e tests/test_audio_sseq.c: testes sintéticos de tabelas SDAT/FAT, SWAR, PCM/ADPCM, cabeçalho SSEQ, tracks e eventos.

**Ainda não há som reproduzido.** O player já executa tracks SSEQ e emite eventos de nota, mas ainda não conecta esses eventos aos instrumentos/vozes, nem ao driver PXI ou ao dispositivo SDL2. O contador PXI em runtime/hle.c permanece provisório e responde que as listas terminaram sem executar o driver. O player de tracks SSEQ, a integração de SBNK/SWAR com as vozes, o driver PXI e a saída SDL2 serão implementados em etapas seguintes.

## Requisitos de desempenho e robustez

- Nenhuma alocação, acesso a arquivo ou espera bloqueante no caminho de renderização de áudio.
- Decodificar e preparar recursos fora do ciclo de mistura; reutilizar buffers e cache de amostras.
- Processamento em blocos de tamanho fixo, mantendo fase, cursor de amostra e estado de envelopes entre blocos.
- Fila de áudio limitada para desacoplar os passos do jogo da taxa do dispositivo; contabilizar underruns em vez de bloquear o jogo.
- Conversão/resampling para o formato realmente aberto no SDL2, com limites e saturação explícitos.
- Testes determinísticos para parser, sequenciador, driver, mixer, loops e sincronização.
- Os arquivos originais da ROM nunca são adicionados ao repositório.

## Próximas etapas

1. Mapear na decompilação pret/pokeplatinum as chamadas NNS_Snd e o formato exato das listas PXI enviadas em canal 7.
2. Completar o player SSEQ com os opcodes de loop/variáveis usados em Platinum e conectar os eventos de nota ao resolvedor SBNK/SWAR e às vozes do mixer.
3. Ligar o player SSEQ ao resolvedor SBNK/SWAR e ao mixer de 16 vozes, incluindo os envelopes e os comandos de canal usados por Platinum.
4. Substituir a simulação de término de PXI por comandos realmente enfileirados e concluídos pelo driver nativo.
5. Integrar SDL2 Queue Audio, sincronização, pause/resume, volume e diagnóstico de underruns.
6. Comparar músicas e efeitos contra referências do mesmo jogo em ROM fornecida localmente.
