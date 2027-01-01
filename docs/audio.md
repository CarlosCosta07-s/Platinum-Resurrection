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

## O que toca hoje

O som sai pelo caminho do próprio jogo: a biblioteca SND recompilada monta as listas de comandos e `runtime/sound.c` as executa no lugar do ARM7. O sequenciador e os 16 canais vêm do eidos (`third_party/eidos/ORIGEM.md`), e a saída é SDL2 a 32768 Hz estéreo. Há um controle de volume em Options > Comfort.

Os módulos `runtime/audio_*.c` acima continuam no repositório com seus testes, mas não participam da reprodução.

Diagnóstico: `PLAT_AUDIO_TRACE=1` lista sequências e canais diretos; no modo sem janela, `PLAT_AUDIO_DUMP=saida.wav` grava a mistura.

**Falta:** alarmes de áudio (usados por streaming), conferir músicas e efeitos em batalha e em mais mapas, ouvir em Windows e comparar com um console.

## Requisitos de desempenho e robustez

- Nenhuma alocação, acesso a arquivo ou espera bloqueante no caminho de renderização de áudio.
- Decodificar e preparar recursos fora do ciclo de mistura; reutilizar buffers e cache de amostras.
- Processamento em blocos de tamanho fixo, mantendo fase, cursor de amostra e estado de envelopes entre blocos.
- Fila de áudio limitada para desacoplar os passos do jogo da taxa do dispositivo; contabilizar underruns em vez de bloquear o jogo.
- Conversão/resampling para o formato realmente aberto no SDL2, com limites e saturação explícitos.
- Testes determinísticos para parser, sequenciador, driver, mixer, loops e sincronização.
- Os arquivos originais da ROM nunca são adicionados ao repositório.
