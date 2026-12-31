# Dead to Rights: Retribution — Recomp PC

Recompilação nativa para PC de **Dead to Rights: Retribution** (Xbox 360) feita com
[ReXGlue](https://github.com/rexglue) 0.15.0, acompanhada de um **launcher nativo em
Português do Brasil** (Win32 + GDI+, sem Electron/WebView), de uma ferramenta de
**tradução PT-BR** para os textos do jogo, de **otimização automática de desempenho
para qualquer PC com opções gráficas até 4K (3840×2160)** e de atalhos no jogo (**F10**
abre o overlay de gráficos, **F11** alterna tela cheia e o ponteiro do mouse fica oculto
durante o jogo).

> Este repositório **não inclui os arquivos do jogo original**. É necessário ter uma
> cópia legal de Dead to Rights: Retribution (Xbox 360) em `game/` para compilar e jogar.
> Marcas, nomes e ícones de troféus derivados do jogo pertencem aos seus detentores.

## Recursos

### Launcher (`DeadToRightsLauncher.exe`)

- Interface fiel ao mockup `launcher/art/reference_0.jpg`: janela em camadas (DIB 32 bpp +
  `UpdateLayeredWindow`), arte embutida no executável, fontes GDI+ e repintura **somente
  em eventos** (sem timer nem render contínuo).
- Abas **Início, Gráficos, Controles, Troféus e Tradução**, além do modal Sobre.
- **JOGAR** executa `DeadToRightsRecomp.exe --game_data_root="<dados>"`. O executável é
  usado de `<raiz>\out\build\win-amd64\Release\` quando esse runtime externo existe
  (desenvolvimento) ou, caso contrário, do runtime embutido extraído em
  `%LOCALAPPDATA%\DeadToRightsRecomp\runtime\`. `<dados>` é `<raiz>\game`, `<raiz>`
  (quando `Default.xex` está direto na raiz) ou a subpasta imediata que contém
  `Default.xex` (ex.: `<raiz>\Dead to Rights Retribution`). O launcher identifica a
  pasta do jogo por `game\Default.xex` (layout do projeto), `Default.xex` na própria
  raiz ou `Default.xex` numa subpasta imediata (pasta portátil onde a pessoa coloca o
  jogo); a barra de status mostra `Pronto para jogar • <raiz>`, avisa
  `Coloque os arquivos do jogo em game\ (falta Default.xex).` quando o executável existe
  mas os arquivos originais não, e avisa `Jogo identificado, mas falta o executável
  compilado.` quando só há o jogo e o launcher foi compilado sem runtime embutido. Sem
  `Default.xex`, **JOGAR** não inicia o jogo. Na aba **Início**, o botão **Selecionar
  jogo** (ao lado do selo de versão) abre o seletor de pasta a qualquer momento. Se o
  launcher estiver numa pasta sem projeto local, ele procura em cada disco fixo
  `<disco>:\DeadToRightsRecomp`; se não achar, **JOGAR** também abre o seletor. A pasta
  escolhida é normalizada para a raiz com `out\build\win-amd64\Release\DeadToRightsRecomp.exe`,
  `game\Default.xex` ou `Default.xex` (inclusive em subpasta imediata) e fica gravada em
  `DeadToRightsLauncher.ini` (`[jogo] root_dir`), sendo reutilizada nos próximos inícios.
  Se a pasta ao lado do launcher tiver o jogo local e runtime embutido ou externo, ela
  tem prioridade sobre o INI.
- **Runtime embutido**: o `DeadToRightsLauncher.exe` empacota como recursos `RCDATA`
  (IDs 201–222, manifesto `runtime_embed.tsv` no ID 105) o `DeadToRightsRecomp.exe`
  compilado (62.832.128 bytes), as 20 DLLs do SDK ReXGlue/SDL3/Tracy e o
  `DeadToRightsRecomp.toml` limpo de `config/` (22 arquivos, 83.248.202 bytes). Na
  primeira execução em uma pasta sem o runtime externo, o launcher extrai tudo para
  `%LOCALAPPDATA%\DeadToRightsRecomp\runtime` (via arquivo `.tmp` + `MoveFileEx`), sem
  nunca sobrescrever o TOML do jogador; nas execuções seguintes só regrava o que estiver
  ausente ou com tamanho diferente. O TOML extraído é o perfil de baixo consumo limpo, já
  com `user_language = 1`; o overlay de tradução é ativado nele em seguida (veja abaixo).
  Se `out\build\win-amd64\Release\DeadToRightsRecomp.exe` existir ao lado do jogo, ele é
  usado e nada é extraído.
- **Overlay de tradução embutido**: o launcher também empacota os 13 `.xen` do overlay
  PT-BR (IDs 301–313, manifesto `overlay_embed.tsv` no ID 106; 789.552 bytes no total).
  Ao identificar a raiz do jogo, o launcher extrai/atualiza os arquivos em
  `<raiz>\traducao_ptbr\Packages\us` (compara o conteúdo; só regrava se ausente ou
  diferente) e grava `title.game_vfs_overlay = "<raiz>\\traducao_ptbr"` no TOML na
  primeira execução, deixando o overlay **ativo por padrão**. O botão **Ativar overlay ao
  iniciar o jogo** liga/desliga e persiste a escolha em `DeadToRightsLauncher.ini`
  (`[prefs] overlay=0/1`); com `overlay=0` o launcher não reativa o overlay. Launcher
  final: **86.657.236 bytes**, SHA-256
  `fa54a91c3fae59ef324eda249ca20a33eb5df9e5221531920f49f0323c821457`.
- **Idioma base do jogo**: o launcher fixa `runtime.kernel.user_language = 1` (English,
  pacote `Packages\us`) no TOML do runtime e migra automaticamente TOMLs antigos com
  `user_language = 9` (ou `0`) ao abrir. O jogo original só traz os pacotes `e/f/it/uk/us`;
  o valor 9 resolve para `Packages\pg`, que não existe, e por isso o overlay PT-BR (que
  vive em `Packages\us`) nunca era lido. Com o valor 1 o jogo monta `us` e lê o overlay
  por cima.
- **Gráficos e otimização para qualquer PC (até 4K)**:
  - Resolução de **960×540 até 3840×2160 (4K)**, com Full HD, QHD, HD e qHD, mais
    **tela cheia** e **tela cheia exclusiva** (`ui.fullscreen_exclusive`). A resolução é
    gravada em `ui.resolution` e sincronizada com `ui.video_mode_width`,
    `ui.video_mode_height` e `ui.video_mode_refresh_rate` (60 Hz).
  - **Escala de resolução interna limitada a 4K**: 1080p com 2× desenha em 3840×2160,
    720p com 3× desenha em 3840×2160, 1440p e 4K só permitem 1×; a interface mostra a
    resolução efetiva do jogo e a resolução interna.
  - Botão **Otimizar para este PC**: detecta hardware com Win32 puro (sem WMI) —
    núcleos/nome da CPU (`GetNativeSystemInfo` e registro `ProcessorNameString`), RAM
    (`GlobalMemoryStatusEx`), GPU/VRAM (`DriverDesc` e
    `HardwareInformation.qwMemorySize` na classe de display do registro, com fallback
    `EnumDisplayDevicesW`) e resolução máxima do monitor (`EnumDisplaySettingsW`, até 4K).
    Classifica em quatro perfis: **Desempenho** (720p, sem AA, perfil conservador para
    integradas/GPUs fracas), **Equilibrado** (até 1080p, anisotrópico 4×), **Qualidade**
    (até 1440p, anisotrópico 8×) e **Ultra** (até 4K, anisotrópico 16×, para GPUs dedicadas
    com 6 GB+ de VRAM e pelo menos 8 GB de RAM/4 núcleos lógicos; escala 1×, VSync/60 FPS,
    shaders assíncronos e half-pixel ligados, MSAA/tearing desligados). A resolução final
    nunca passa do maior modo suportado pelo monitor.
  - Na **primeira execução** (quando o TOML ainda não existe), o launcher cria o TOML já com
    o perfil recomendado para o PC; nas execuções seguintes não regrava nada sem ação do
    usuário. TOMLs antigos sem `ui.video_mode_*` recebem as chaves novas uma vez,
    preservando a resolução/qualidade escolhidas.
  - Também há driver (D3D12/Vulkan), VSync, limite de FPS, anisotrópico, MSAA 2x, shaders
    assíncronos, half-pixel, tearing, botão **Aplicar perfil de baixo consumo (720p)**,
    salvar e recarregar. Tudo é gravado no `DeadToRightsRecomp.toml` ao lado do executável
    do jogo.
- **Controles**: teclado/mouse, mouse Look, passthrough, sensibilidade, deadzones,
  vibração e restauração dos padrões.
- **Troféus**: as **50 conquistas reais** (1000 G) extraídas do XEX (`metadata/`), com
  nomes/descrições em PT-BR e ícones 64×64 embutidos em sprite sheet 10×5.
  - Clique seleciona; botão **Desbloquear/Bloquear troféu** alterna; **clique direito**
    no troféu também alterna; **Desbloquear todos** / **Zerar**.
  - **Som sintetizado** (PCM gerado em memória, `PlaySound` assíncrono) ao desbloquear,
    com chave liga/desliga.
  - Progresso persistido em `DeadToRightsLauncher.ini`, ao lado do launcher (o mesmo INI
    guarda a pasta do projeto escolhida no seletor, em `[jogo] root_dir`).
- **Tradução**: mostra o idioma base fixo (`runtime.kernel.user_language = 1`, pacote
  `us`; não há pacote nativo pt-BR), a ativação do overlay (`title.game_vfs_overlay`), o
  status honesto da tradução e o comando para regerar o overlay.
- Consumo em repouso medido: **31,3 ms de CPU em 5 s** (0,63% de um núcleo),
  ~26 MB de working set.

### Jogo recompilado

- Recompilação estática com ReXGlue 0.15.0; código gerado em `generated/default`
  (fora do git, regenerável com `rexglue codegen`).
- **Overlay de gráficos no jogo** (tecla **F10**, `src/GraphicsOverlay.cpp`): edita as
  configurações do SDK pelo próprio registro de settings. Inclui **perfis rápidos**
  (Desempenho 720p, Equilibrado 1080p, Qualidade 1440p e Ultra 4K/2160p), resolução da
  janela/modo de vídeo até **3840×2160 (4K)** sincronizada com `ui.video_mode_width/height`,
  sliders de modo de vídeo até 3840×2160, taxa de atualização até 240 Hz e escala de
  resolução interna limitada a 4K (1080p 2× e 720p 3× chegam a 3840×2160; 1440p/4K ficam
  em 1×). Alterar a resolução rebaixa automaticamente uma escala que passaria de 4K.
  O cabeçalho mostra os atalhos configurados `ui.bind.graphics` (F10) e
  `ui.bind.fullscreen` (F11).
- **Tela cheia no F11 e ponteiro oculto** (`src/GameWindowTweaks.cpp/.h`):
  - **F11** é um overlay somente de atalho (`ui.bind.fullscreen`, padrão F11, configurável
    como qualquer binding do SDK): `OnToggle` alterna `ui.fullscreen` na camada de runtime
    — o watch do SDK recalcula o modo e chama `SetFullscreen` no driver na hora — e
    retorna `true` para continuar invisível, sem abrir janela.
  - O ponteiro do mouse fica **oculto na área cliente do jogo** enquanto a janela está em
    primeiro plano e nenhum overlay, diálogo do SDK ou input exclusivo precisa dele. A
    subclasse Win32 do HWND do jogo trata `WM_SETCURSOR` (só `HTCLIENT`), `WM_MOUSEMOVE`,
    `WM_ACTIVATE`/`WM_SETFOCUS` e um timer de 100 ms, sempre preservando o cursor nativo na
    barra de título/janelas externas e devolvendo o cursor ao F10 e aos diálogos. O hook é
    removido em `OnStop`, `OnRelease` e `WM_NCDESTROY`.
- **Sem exigência de AVX/AVX2/AVX-512**: `CMakeLists.txt` aplica
  `-mno-avx -mno-avx2 -mno-avx512f` aos alvos `DeadToRightsRecomp`,
  `DeadToRightsRecomp_common` e `DeadToRightsRecomp_recompiled` (piso SSE4.1).
  - Auditoria do executável gerado (build atual com F11/cursor, 62.832.128 bytes) com
    `llvm-objdump`: **13.395.209 instruções inspecionadas, 0 instruções VEX**, 0 usos de
    `ymm`/`zmm`.
  - As DLLs do SDK ReXGlue usam AVX apenas depois de checar a CPU via CPUID.
- **Perfil de baixo consumo** em `config/DeadToRightsRecomp.toml` (2.122 bytes, SHA-256
  `bb0022b3f292e72955e06f796164c653db21855fb86db52a26f69e7c2b4d246b`): fullscreen,
  `fullscreen_exclusive = false`, `resolution = "1280x720"`,
  `video_mode_width = 1280`, `video_mode_height = 720`, `video_mode_refresh_rate = 60.0`,
  VSync, limite de 60 FPS, escala 1×1, anisotrópico 0, sem MSAA/shaders
  assíncronos/half-pixel/tearing, teclado/mouse desligado e `user_language = 1`
  (English, pacote `us`, base do overlay PT-BR), com comentários sobre F10/F11 e o cursor.
  Esse arquivo é o modelo limpo embutido
  no launcher (ID 202); na primeira execução o launcher aplica o perfil recomendado para o
  hardware da máquina.

### Tradução PT-BR

| Parte | Status |
| --- | --- |
| Launcher (UI, mensagens, abas) | 100% em PT-BR |
| 50 troféus (nomes, descrições, ícones) | 100% em PT-BR |
| Textos do jogo (`tools/traduzir_ptbr.py`) | **Completa por realocação (modo total), ativa por padrão**: 3.803 strings elegíveis traduzidas/revisadas; 4.250 ocorrências traduzidas em 13 arquivos (84,9% dos 5.009 registros com texto); pool único de 3.971 strings; 423 idênticas ao original (créditos, nomes próprios e palavras iguais em PT/EN) e 24 ignoradas sem letras/chaves literais; dublagem/áudio permanece em inglês |

O script `tools/traduzir_ptbr.py` (Python 3, somente biblioteca padrão):

1. Lê os `.xen` de `game/Packages/us` (nunca altera `game/`).
2. Localiza as tabelas de strings (13 pacotes com tabelas: 23 tabelas, 5.309 registros,
   5.009 com texto, **3.827 strings únicas** — 3.803 elegíveis e 24 ignoradas por não
   terem letras ou por usarem chaves literais; 2 pacotes stub vazios são ignorados).
3. Traduz as strings únicas via **Google Translate** (`translate_a/single`, padrão) ou
   **Bing Translator** (`--backend bing`, fallback quando o Google bloqueia com HTTP 429),
   em lotes de marcadores HTML `<a i="N">...</a>` (até 850 caracteres por requisição;
   strings com quebra de linha ou longas vão em requisição própria). Usa cache em
   `tools/.cache/traducao_ptbr.json`, remove `U+200B` e mascara os glifos
   `U+E000..U+E0FF` como `{G0}`..`{G255}` (validados na volta).
4. Aplica a tradução no **modo total** (padrão): todos os registros traduzidos (`ok` e
   `nao_cabe`, inclusive os que caberiam no slot original) passam a apontar (`f0`/`f1`) para
   um **novo pool UTF-16BE anexado ao fim do blob descompactado do stream 1**, alinhado a
   16 bytes e deduplicado por texto traduzido dentro de cada arquivo. O blob original fica
   intacto; só `f0`/`f1` dos registros traduzidos mudam, e os campos `hash`/`f5` são
   preservados. `PT_MANUAIS` tem 508 entradas de override (menus, HUD, tutoriais, combate e
   glossário) com precedência sobre o cache; preserva glifos `{G0}`..`{G255}` e espaços nas
   pontas.
   - `--in-place` (alternativa): aplica só o que cabe no slot UTF-16 original, sem ampliar o
     pool; os demais textos ficam em inglês.
   - `--repack` (alternativa experimental): repactua o pool dentro da mesma região (atualiza
     `f0`/`f1` e reaproveita o NUL de strings vizinhas para registros vazios).
5. Recompacta apenas o stream zlib 1 (nível 9), atualiza no cabeçalho o tamanho comprimido
   **`comp1` (0x140) e o tamanho descompactado `uncomp1` (0x144)** e **recalcula o padding
   de zeros para alinhar o início do stream 2 e o fim do arquivo a 16 bytes**, como em
   todos os 27 `.xen` originais. No jogo recompilado, `sub_82779958`/`sub_82781480`/
   `sub_8277FFB0`/`sub_8277F580` leem esses tamanhos dinamicamente, então o blob maior é
   aceito sem mudar nenhum outro campo do cabeçalho. O stream 2 comprimido é copiado byte a
   byte; só o padding muda de tamanho quando `comp1` muda. Reconstruir os 27 originais sem
   alterações com essa rotina reproduz os arquivos byte a byte.
6. Grava somente os `.xen` modificados em `traducao_ptbr/Packages/us/` e o relatório
   `traducao_ptbr/relatorio_ptbr.json` (com `modo_aplicacao = "total"`, `aplicacao`,
   `pool_strings_unicas`, `pool_reuso` e tamanhos de stream por arquivo).

Como gerar e ativar:

```powershell
python -X utf8 tools\traduzir_ptbr.py                  # Google Translate (padrao)
python -X utf8 tools\traduzir_ptbr.py --backend bing   # Bing (fallback; usado no overlay atual)
# opcoes: --offline (so cache), --dry-run (estatisticas), --workers N, --max-retries N,
#         --no-batch, --in-place (estrito antigo), --repack (experimental), --out PASTA
```

O launcher já traz o overlay embutido: extrai os 13 `.xen` para
`<raiz>\traducao_ptbr\Packages\us` e ativa `title.game_vfs_overlay = "<raiz>\\traducao_ptbr"`
**automaticamente** na primeira execução (ou ao selecionar outra pasta de jogo). Na aba
**Tradução**, o botão **Ativar overlay ao iniciar o jogo** desliga/religa e grava
`[prefs] overlay=0/1` no INI; desligado, o launcher grava `game_vfs_overlay = ""` e não
reativa sozinho.

> **Correção do alinhamento (31/12/2026):** o teste de inicialização anterior mostrou que
> o overlay estrito completo deixava o jogo em tela preta; sem overlay o jogo renderiza a
> logo Namco, com `w_main_world.xen` modificado sozinho também dava tela preta, e os 12
> stringtables chegavam à logo. A causa encontrada offline foi o `rebuild_xen`: ele
> preservava a quantidade antiga de zeros do padding, então o novo `comp1` desalinhava o
> stream 2 (no `w_main_world.xen`, `0x620DF` em vez de `0x620E0`) e o fim do arquivo
> (538.703 bytes em vez de múltiplo de 16). Todos os 27 `.xen` originais têm stream 2 e
> fim alinhados a 16 bytes. O `rebuild_xen` foi corrigido para recalcular o padding; os 27
> originais reconstruídos sem mudanças ficam **byte a byte idênticos** aos originais e o
> novo `w_main_world.xen` do overlay põe o stream 2 em `0x62140` e fecha em 538.800 bytes
> (alinhado). O overlay inteiro foi regenerado e validado estruturalmente offline; o
> usuário executou o jogo com essa versão (log `DeadToRightsRecomp_003.log`,
> 14:36:19–14:36:48): o boot chegou ao menu principal, sem tela preta e sem aviso de
> overlay, mas com textos em inglês (veja a correção do idioma abaixo).

> **Correção do idioma (31/12/2026):** o menu continuava em inglês porque o TOML tinha
> `user_language = 9`. A imagem `Default.xex` foi descriptografada/descomprimida para
> análise: a tabela de idiomas em `0x82f91bd0` mapeia 9 → `n` e 11 → `us`, e as funções
> `sub_8294AD68`/`sub_82772878`/`sub_8294AB68` fazem o índice 9 cair em `Packages\pg`
> (que não existe; o jogo só traz `e/f/it/uk/us`), então o jogo nunca lia
> `Packages\us`/o overlay. Com `user_language = 1` (English) e país padrão 103, o
> índice resolvido é 11 (`us`). O launcher agora grava `user_language = 1` no TOML,
> migra TOMLs antigos com 9 (ou 0) ao abrir e removeu a opção "Português — Brasil (9)"
> da aba Tradução; o TOML do jogador (`%LOCALAPPDATA%\DeadToRightsRecomp\runtime`), o de
> `out\build\win-amd64\Release` e o `config/` foram atualizados para 1. O teste em jogo
> com o valor 1 ainda depende do usuário (a ordem vigente aqui é não abrir o jogo).

**Status real da tradução do jogo:** completa por realocação (modo total), revisada e
ainda **não validada em gameplay** (a ordem vigente nesta máquina é não abrir o jogo; o
usuário tem testado). As 3.803 strings elegíveis estão traduzidas (3.801 chaves distintas
no cache, 0 sem tradução; 508 overrides em `PT_MANUAIS`): **4.250 ocorrências traduzidas
em 13 arquivos = 84,9% dos 5.009 registros com texto** — 1.695 realocações de textos que
cabiam no slot e 2.555 de textos que não cabiam, num **pool único de 3.971 strings**
(279 reusos por deduplicação). As 423 strings restantes idênticas ao original são créditos,
nomes próprios e palavras iguais em PT/EN (`Tutorial`, `Extras`, `Visual`, `Bronze`,
`TOTAL:` etc.); as 24 ignoradas não têm letras ou usam chaves literais.

A revisão manual aplicou um glossário único em menus, HUD, tutoriais, objetivos,
legendas e textos de conceito: cão `Shadow` (não "Sombra"), gangue `União` (não
"Sindicato"), `Tríade`/`Tríades` (não "Triad"), sobrenome `Slate` (não "Ardósia"),
`Torre Temple`/`Cobertura de Temple`/`Guarda de Temple` (não "Templo"), `Agarrão`/`Agarrar`
(Clinch), `Finalização`/`Finalizações` (Takedown), `Esquiva`/`Esquivar` (Dash), `Abate
Silencioso` (Silent Kill), `Esgueirar`/`Furtividade` (Sneak), `Cobertura` (Cover, não
"Capa"), `Arremessar` (Throw, não "Jogar"), `Modo Foco`, `Contra-ataque`, `Quebra de
Guarda`, `Bloqueio`, `helicóptero de ataque` (Gunship), `Base Alpha GAC`, `Cais 765`,
`Chinatown`, `Bar do Phillie`, `Preacherman`, `LOCUTOR GAC` e títulos de fases em PT
(`Fora dos Trilhos`, `Fim da Linha`, `Sete Seis Cinco`, `Renovação Urbana`, `Expiação`,
`História Moldura`, `O Jeito Antigo`, `Quebra-Greves`, `Boxe com Shadow`, `Retribuição`).
Tags de falante e erros de gênero/concordância foram normalizados (`POLICIAL n`, `TRÍADE n`,
`UNIÃO n`, `FAITH`, `PARAMÉDICO`, `BRIGÃO`, `LOCUTOR GAC`, `TEMPLE (rádio)` etc.).

O overlay total foi validado estruturalmente offline: os 27 `.xen` originais reconstruídos
sem mudanças ficam byte a byte idênticos; nos 13 arquivos do overlay o cabeçalho difere
apenas em `0x140..0x147` (`comp1`/`uncomp1`), o stream 2 comprimido e o blob original fora
de `f0`/`f1` ficam intactos, o pool é sequencial/deduplicado e o padding é de zeros. O
overlay tem **789.552 bytes** no total; o `w_main_world.xen` passa de 535.840 para 572.432
bytes (blob 4.003.220 → 4.164.800; `comp1` 398.363 → 434.955). `game/Packages/us` não foi
alterado. **A dublagem/áudio continua em inglês** (o jogo não traz pacote de áudio PT-BR);
menus, HUD, objetivos, tutoriais, legendas e textos estão em PT-BR. O modo total depende
da leitura dinâmica de `comp1`/`uncomp1` pelo jogo recompilado (confirmada estaticamente),
mas o boot/uso em jogo ainda não foi testado; se algo falhar, a aba **Tradução** permite
desligar o overlay, ou regerar com `--in-place`.

## Estrutura do repositório

```
CMakeLists.txt                  projeto ReXGlue (jogo) + flags sem AVX
CMakePresets.json               presets originais do ReXGlue
DeadToRightsRecomp_manifest.toml
config/DeadToRightsRecomp.toml  perfil de baixo consumo (modelo)
src/                            codigo host do jogo (app, overlay F10, F11/cursor, hooks)
launcher/                       codigo-fonte do launcher nativo
  art/base.png, trophies.png    arte embutida (fundo e sprite sheet 10x5)
  data/trofeus_ptbr.tsv         catalogo PT-BR dos 50 trofeus
  *.cpp, *.h, resources.rc, app.ico, app.manifest
  runtime_embed.tsv             manifesto dos arquivos do runtime embutido (id|arquivo)
  overlay_embed.tsv             manifesto dos .xen do overlay PT-BR embutido (id|arquivo)
scripts/build-launcher.ps1      build do launcher com MinGW-w64
tools/traduzir_ptbr.py          gerador do overlay de traducao PT-BR
metadata/                       achievements.toml + icones 64x64 extraidos do XEX
```

Fora do git (via `.gitignore`): `game/`, `out/`, `generated/`, `launcher/build/`,
`DeadToRightsLauncher.exe`, `DeadToRightsLauncher.ini`, `traducao_ptbr/`,
`tools/.cache/`, logs e copias de trabalho.

## Como compilar

### Pré-requisitos

- Windows 10/11 x64 com GPU compatível com Direct3D 12.
- Arquivos do jogo original em `game/` (incluindo `game/Default.xex`).
- **ReXGlue SDK 0.15.0** (ex.: `E:\rexglue\sdk-0.15.0\win-amd64`) com LLVM/Clang e
  Ninja Multi-Config disponíveis (o projeto foi compilado com
  `E:/rexglue/llvm/clang+llvm-22.1.0-x86_64-pc-windows-msvc/bin/clang++.exe` e Ninja).
- **MinGW-w64** (`g++` 13+ e `windres`) para o launcher — usado em `C:\mingw64\mingw64\bin`.
- Python 3 apenas para a ferramenta de tradução.

### 1. Código gerado (se `generated/` não existir)

```powershell
& 'E:\rexglue\sdk-0.15.0\win-amd64\bin\rexglue.exe' codegen
```

### 2. Jogo recompilado

```powershell
cmake -S . -B out\build\win-amd64 -G "Ninja Multi-Config" -DCMAKE_PREFIX_PATH=E:\rexglue\sdk-0.15.0\win-amd64
cmake --build out\build\win-amd64 --config Release
```

Saída: `out\build\win-amd64\Release\DeadToRightsRecomp.exe` (+ DLLs do SDK copiadas
pelo build). Para aplicar o perfil de baixo consumo, copie
`config\DeadToRightsRecomp.toml` para essa pasta.

### 3. Launcher nativo

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\build-launcher.ps1
```

Gera `DeadToRightsLauncher.exe` na raiz do projeto. Opções: `-Output <exe>`,
`-Compiler <g++.exe>`, `-Windres <windres.exe>`. Quando
`out\build\win-amd64\Release\` tem o executável compilado e as DLLs, o script embute o
runtime inteiro (22 arquivos; o TOML vem de `config\DeadToRightsRecomp.toml`) e gera um
launcher autocontido. Se `traducao_ptbr\Packages\us\` tiver os 13 `.xen` gerados por
`tools/traduzir_ptbr.py`, o script embute também o overlay (IDs 301–313, manifesto no ID
106). Se algum arquivo do runtime ou do overlay faltar, avisa e gera o launcher sem
aquele pacote embutido.

### 4. Executar

```powershell
.\DeadToRightsLauncher.exe
```

O launcher detecta a raiz subindo a partir da própria pasta até encontrar
`out\build\win-amd64\Release\DeadToRightsRecomp.exe` (ou `CMakeLists.txt`, ou
`game\Default.xex`, ou `Default.xex`). Ele pode ficar na raiz do projeto ou em
`launcher\build\`. Se não encontrar nada ao redor (ex.: `DeadToRightsLauncher.exe`
baixado do release numa pasta qualquer), procura em cada disco fixo a pasta
`<disco>:\DeadToRightsRecomp` e, achando, grava a raiz em
`DeadToRightsLauncher.ini` (`[jogo] root_dir`). Se mesmo assim não achar, a barra de
status mostra `Jogo não encontrado. Use Selecionar jogo para escolher a pasta.` e tanto
o botão **Selecionar jogo** (aba Início) quanto **JOGAR** abrem o seletor de pasta;
escolha a raiz do projeto (a que contém
`out\build\win-amd64\Release\DeadToRightsRecomp.exe`), a pasta `Release`, a pasta
`game` ou a pasta onde estão os arquivos originais (`Default.xex`, na raiz ou em
subpasta imediata). A escolha é salva no mesmo INI e a barra de status confirma
`Pasta do jogo: <raiz>`; uma pasta inválida mostra o caminho escolhido no aviso.

Sem runtime externo em `<raiz>\out\build\win-amd64\Release\`, o launcher usa o runtime
embutido: extrai os 22 arquivos para `%LOCALAPPDATA%\DeadToRightsRecomp\runtime` e
executa o jogo de lá (o `--game_data_root` continua apontando para os arquivos
originais ao lado do launcher/raiz escolhida). O overlay embutido é extraído para
`<raiz>\traducao_ptbr\Packages\us` e ativado no TOML do runtime. Sem `Default.xex` (o
release não inclui os arquivos de `game/`) o launcher avisa e não inicia o jogo; sem
runtime externo e sem runtime embutido (build de desenvolvimento feito sem a pasta
`Release`), avisa `Jogo identificado, mas falta o executável compilado.` e não inicia.
Falha de escrita no cache mostra `Falha ao extrair o jogo embutido.`; falha ao extrair o
overlay mostra `Falha ao extrair o overlay de tradução.`.

**Pasta portátil com os assets:** `Desktop\Nova pasta` tem o launcher autocontido
(final, **86.657.236 bytes**, SHA-256
`fa54a91c3fae59ef324eda249ca20a33eb5df9e5221531920f49f0323c821457`), a pasta
`Dead to Rights Retribution\` com os arquivos originais (`Default.xex`) e o overlay
extraído em `traducao_ptbr\`. O launcher identifica a pasta local (`Pronto para jogar •
<pasta>`), atualiza o runtime embutido em `%LOCALAPPDATA%\DeadToRightsRecomp\runtime`
(22 arquivos, `DeadToRightsRecomp.exe` novo idêntico ao de `out\build\win-amd64\Release`,
SHA-256 `e9df73d6ed531e4f07f9d57ed0f2c6c0c69e213b200dd9195ed92eb5c223699a`), grava
`root_dir=Desktop\Nova pasta` no INI, extrai o overlay para a pasta local e mantém
`game_vfs_overlay = "<Desktop\Nova pasta>\traducao_ptbr"` no TOML do runtime. O TOML
existente do jogador foi preservado byte a byte nesta atualização (conteúdo e mtime
iguais), mantendo o perfil já migrado: `fullscreen = true`,
`fullscreen_exclusive = false`, `resolution = "1600x900"`,
`video_mode_width = 1600`, `video_mode_height = 900`,
`video_mode_refresh_rate = 60.0`, `anisotropic_override = 0` e `user_language = 1`; para
aplicar o perfil recomendado para esta máquina, basta clicar em **Otimizar para este PC**
na aba **Gráficos**. TOMLs antigos com `user_language = 9` continuam sendo migrados para
1 na abertura.

## Estado verificado

- **Histórico de versões anteriores (superado pelo build 4K + F11/cursor de 31/12/2026):** build do
  launcher e do jogo (EXIT=0); testes funcionais do launcher por
  mensagens de janela (`PostMessage`) em versões anteriores — abas, alternância de
  gráficos/controles, gravação do TOML, perfil de baixo consumo, troféus
  (desbloquear/bloquear/todos/zerar, som, persistência INI), toggle de overlay
  (liga/desliga/religa gravando `game_vfs_overlay`), modal Sobre, minimizar/maximizar,
  **JOGAR** (processo do jogo iniciado com `--game_data_root` e encerrado em seguida),
  busca automática em `<disco>:\DeadToRightsRecomp`, seletor de pasta, launcher portátil,
  runtime embutido (85.820.414 bytes, 22 arquivos) e overlay embutido (86.508.854 bytes,
  13 `.xen`, SHA-256 `53593976608de68d3812591957338e1796734e266b672bbe640210f160b094ce`).
  Detalhes dos testes anteriores de runtime embutido: pasta local com `Dead to Rights
  Retribution\Default.xex` extraiu 22 arquivos (83.222.196 bytes) com 0 diferenças de
  SHA-256 em relação às fontes (`DeadToRightsRecomp.exe` SHA-256
  `40598b280ed2cb4aafc87c82b410deca0ca6b2fd3b5369c69edcaa953f3d10cd`); a segunda execução
  não regravou o exe e preservou um TOML editado; o launcher do repositório usou o
  runtime externo sem extrair nada; `Desktop\Nova pasta` mostrou `Pronto para jogar •
  Desktop\Nova pasta` e o cache real ficou com os 22 arquivos íntegros. Testes de
  inicialização do jogo (31/12/2026, antes da correção): sem overlay renderiza a logo
  Namco; overlay vazio e cópias idênticas dos 13 `.xen` renderizam; overlay antigo com
  `w_main_world.xen` modificado deixa tela preta; os 12 stringtables chegam à logo Namco.
  Auditoria AVX do build anterior: 13.390.901 instruções, 0 instruções VEX (a auditoria
  do build 4K atual está na seção seguinte).
- **Correção do alinhamento (31/12/2026):** os 25 `.xen` com stream (os 2 stubs não têm
  stream) reconstruídos sem mudanças com o novo `rebuild_xen` ficaram byte a byte
  idênticos aos originais. O overlay estrito regenerado (13 arquivos, 1.782 ocorrências
  em 5.009 registros com texto) passou no `verify_overlay_final` (slots, `len`, stream 2,
  cauda e contagem): todos os 13 arquivos têm tamanho múltiplo de 16, padding de zeros,
  somente `comp1` alterado no cabeçalho e stream 2 comprimido idêntico ao original; o
  `w_main_world.xen` tem 538.800 bytes e stream 2 em `0x62140`. O usuário executou o jogo
  com o overlay alinhado (log `DeadToRightsRecomp_003.log`, 14:36:19–14:36:48): o boot
  chegou ao menu principal, sem tela preta e sem aviso de overlay, mas em inglês — o que
  levou ao diagnóstico do idioma.
- **Correção do idioma e overrides do menu (31/12/2026, sem abrir o jogo; build anterior ao modo total, hoje superado):** novo build
  gerou launcher de **86.508.144 bytes** (SHA-256
  `aaf45a220aa9ea6e7889d89f69422d8cd9af491fe2ccc73607daf98780914701`), com o TOML embutido
  (ID 202) trazendo `user_language = 1` e os 13 `.xen` novos (684.896 bytes no total)
  idênticos aos 13 recursos `RCDATA` 301–313. Em pasta temporária com runtime embutido, a
  primeira execução extraiu 22 arquivos de runtime e o TOML com `user_language = 1`,
  extraiu os 13 `.xen` idênticos ao repositório e gravou `game_vfs_overlay =
  "<raiz>\\traducao_ptbr"` e `root_dir=<raiz>`; a segunda execução não regravou overlay
  nem TOML (mtimes iguais); o botão da aba Tradução desligou (`game_vfs_overlay = ""`,
  `overlay=0`), religou (`overlay=1`) e o estado desligado persistiu após reiniciar sem
  forçar reativação; com TOML alterado para `user_language = 9` e overlay vazio, a
  execução seguinte migrou para `user_language = 1` e reativou o `game_vfs_overlay`; com
  `[prefs] overlay=0` no INI o TOML também foi normalizado para `user_language = 1` sem
  religar o overlay; o launcher do repositório usou o runtime externo e manteve o overlay
  local (13 arquivos íntegros) gravando o caminho no TOML do projeto; `Desktop\Nova
  pasta` recebeu o novo launcher (SHA-256 conferido), o TOML real em
  `%LOCALAPPDATA%\DeadToRightsRecomp\runtime` ficou com `user_language = 1` e overlay
  apontando para `Desktop\Nova pasta\traducao_ptbr`, e os 13 `.xen` de lá conferem byte a
  byte com o repositório; a aba Tradução foi conferida por captura da janela (layout e
  textos sem corte); em todos esses testes `jogo_aberto=False`.
- **Ferramenta de tradução (verificado offline):** execução online via Bing (3.268
  strings, 0 falhas, cache completo com 3.801 chaves); geração com `--offline` no modo
  total (0 strings sem tradução; 4.250 ocorrências em 13 arquivos; pool de 3.971 strings
  únicas, 279 reusos; 1.695 realocações de textos que cabiam e 2.555 de textos que não
  cabiam); 508 overrides manuais em `PT_MANUAIS` (menus, HUD, tutoriais, combate e
  glossário); roundtrip sem mudanças OK nos 27 `.xen` reais; modos `--in-place` e
  `--repack` preservados como alternativas; retomada por cache e tratamento de HTTP 429
  testados.
- **Tradução total e revisão (31/12/2026, sem abrir o jogo):** `py_compile` OK;
  roundtrip sem mudanças byte a byte idêntico nos 27 `.xen` reais; geração `--offline` do
  overlay total em `traducao_ptbr/` (13 arquivos, 789.552 bytes, 4.250 ocorrências, pool
  de 3.971 strings únicas, 279 reusos) validada pelo verificador estrutural
  (`verify_total.py`): modo `total`, `game/Packages/us` intacto, cabeçalho só difere em
  `0x140..0x147`, stream 2 byte a byte, blob original/`hash`/`f5` preservados, pool
  seqüencial/deduplicado, cauda de zeros e somas do relatório conferidas; `w_main_world.xen`
  com stream 2 realinhado (572.432 bytes, stream 2 em `0x6A4A0`, múltiplo de 16). Revisão manual do cache e
  de `PT_MANUAIS` (508 overrides): termos/gênero/tags/títulos de fases corrigidos, 0 chaves
  sem tradução. Launcher reconstruído na época (EXIT=0) com o overlay total: 86.613.104
  bytes, TOML embutido com `user_language = 1`, 13 recursos `RCDATA` 301–313 idênticos ao
  overlay do repositório; `test_lang_fix.py` e `test_overlay_launcher.py` passaram
  (`TODOS_OK`, `jogo_aberto=False`) em pasta temporária e no repositório (build histórico,
  hoje substituído pelo build atual abaixo).
- **Otimização para qualquer PC até 4K, F11 e cursor oculto (31/12/2026, sem abrir o jogo):**
  - Build do jogo (`cmake --build out\build\win-amd64 --config Release`, EXIT=0) com o
    overlay e o novo módulo `src/GameWindowTweaks.cpp`: `out\build\win-amd64\Release\DeadToRightsRecomp.exe`
    com **62.832.128 bytes**, SHA-256
    `e9df73d6ed531e4f07f9d57ed0f2c6c0c69e213b200dd9195ed92eb5c223699a`. Auditoria AVX
    refeita com `llvm-objdump`: **13.395.209 instruções inspecionadas, 0 instruções VEX**,
    0 usos de `ymm`/`zmm`.
  - Build do launcher (EXIT=0): **86.657.236 bytes**, SHA-256
    `fa54a91c3fae59ef324eda249ca20a33eb5df9e5221531920f49f0323c821457`. Conferência
    byte a byte dos 22 recursos de runtime (201–222, total 83.248.202 bytes; TOML ID 202
    igual a `config/DeadToRightsRecomp.toml`, 2.122 bytes) e dos 13 `.xen` de overlay
    (301–313, 789.552 bytes) contra as fontes: todos iguais. Também corrigido o encerramento
    normal do launcher (o cache de fontes GDI+ agora é liberado antes de `GdiplusShutdown`;
    fechar via `WM_CLOSE` retorna 0 em vez de travamento `0xC0000005` no destrutor estático).
  - F11 e cursor implementados em `src/GameWindowTweaks.cpp/.h` e `src/main.cpp`: overlay
    `fullscreen` registrado com `ui.bind.fullscreen` padrão **F11** (alterna
    `ui.fullscreen` em runtime sem abrir janela), subclasse Win32 do HWND do jogo
    ocultando o ponteiro na área cliente durante o jogo e devolvendo-o em F10,
    diálogos/input exclusivo do SDK e fora da área cliente; `src/GraphicsOverlay.cpp`
    mostra os dois atalhos (`ui.bind.graphics`, `ui.bind.fullscreen`) e a nota do cursor, e
    `config/DeadToRightsRecomp.toml` documenta F10/F11/cursor. Compilação e auditoria AVX
    acima confirmadas; o comportamento em jogo depende do teste do usuário.
  - `test_graphics_4k.py` (**TODOS_OK**, `jogo_aberto=False`): em pasta temporária
    nova, a primeira execução aplicou o perfil recomendado (neste PC: RTX 3060 12 GB,
    Ryzen 7 5700G, 32 GB RAM e monitor 1600×900 → **Ultra/1600×900**, anisotrópico 16×,
    shaders assíncronos e half-pixel ligados, 60 FPS/VSync, escala 1×) e manteve
    `user_language = 1` e overlay ativo; o ciclo de resolução passou por 1920×1080,
    2560×1440 e **3840×2160 (4K)** sincronizando `ui.resolution` e `ui.video_mode_*`; a
    escala em 4K ficou travada em 1×; 1080p com 2× foi aceito e limitado a 2× (3840×2160);
    1440p forçou escala 1×; o toggle de tela cheia exclusiva gravou `true`/`false`;
    **Aplicar perfil de baixo consumo** gravou 1280×720, anisotrópico 0, shaders
    assíncronos/half-pixel desligados e escala 1×; **Otimizar para este PC** reproduziu o
    perfil recomendado; salvar/recarregar preservou overlay e `user_language`; a segunda
    execução não regravou o TOML (mtime igual).
  - `test_toml_migration.py` (**TODOS_OK**, `jogo_aberto=False`): TOML antigo sem
    `ui.video_mode_*`/`fullscreen_exclusive` recebeu as chaves novas preservando
    `resolution = "1600x900"`, anisotrópico 0, 60 FPS e `user_language = 1`, com overlay
    ativo e 22 arquivos de runtime; a segunda execução não regravou o TOML.
  - `test_lang_fix.py` (**TODOS_OK**, `jogo_aberto=False`): 13 recursos 301–313 idênticos
    ao overlay, TOML embutido com `user_language = 1`, migração de `user_language = 9`
    para 1, overlay ativo, e `overlay=0` no INI ainda normaliza o idioma sem religar o
    overlay.
  - `test_overlay_launcher.py` (**TODOS_OK**, `jogo_aberto=False`): extração do runtime
    (22 arquivos) e overlay (13 iguais), segunda execução sem regravar overlay/TOML,
    toggle do overlay desliga/religa persistindo INI/TOML, estado desligado sobrevive a
    reinício, repositório usa runtime externo e overlay local íntegro.
  - Launcher final copiado para `launcher\build\` e `Desktop\Nova pasta` (mesmo SHA-256),
    overlay de `Desktop\Nova pasta` conferido byte a byte; o launcher do Desktop foi
    aberto uma vez sem clicar em **JOGAR** (`jogo_aberto=False`): o runtime real em
    `%LOCALAPPDATA%\DeadToRightsRecomp\runtime` ficou com 22 arquivos e o
    `DeadToRightsRecomp.exe` novo (mesmo SHA-256), e o TOML existente foi preservado byte a
    byte (conteúdo e mtime iguais), mantendo `resolution = "1600x900"`,
    `video_mode_width = 1600`, `video_mode_height = 900`,
    `video_mode_refresh_rate = 60.0`, `fullscreen_exclusive = false`,
    `anisotropic_override = 0` e `user_language = 1`.
  - Overlay in-game atualizado em `src/GraphicsOverlay.cpp`: botões de perfil
    720p/1080p/1440p/4K, combo de resolução até 3840×2160, sliders de modo de vídeo até
    4K, sincronização de `ui.resolution` e limite automático de escala a 4K, além do
    cabeçalho com os atalhos F10/F11 e a nota do cursor — compilado com sucesso (EXIT=0);
    a interação visual do overlay F10 em jogo não foi testada aqui.
- **Não verificado**: clique físico com mouse real (a sessão estava em outro app
  fullscreen; os testes usaram mensagens equivalentes), inicialização do jogo a partir do
  runtime extraído em `%LOCALAPPDATA%\DeadToRightsRecomp\runtime`, **boot em jogo com
  `user_language = 1` e com o overlay total** (pool realocado e `uncomp1` expandido) — o
  usuário testou o boot com o overlay alinhado e `user_language = 9`, que chegou ao menu em
  inglês; depois corrigiu o idioma para 1, mas a ordem vigente aqui é não abrir o jogo —,
  validação em gameplay do modo total e do `--repack`, **validação em jogo das resoluções
  até 4K, dos perfis rápidos do overlay F10, da escala interna limitada a 4K e do perfil
  aplicado por Otimizar para este PC** (a detecção de hardware, os presets e o TOML foram
  testados offline; a saída real em vídeo depende do teste do usuário), **validação em
  jogo do F11 (alternância de tela cheia em runtime) e da ocultação do ponteiro do mouse,
  inclusive o retorno do cursor com F10 e diálogos** (a ordem vigente é não abrir o jogo;
  o código foi compilado e auditado, mas não executado aqui), e revisão contínua
  de eventuais textos de diálogo que só aparecem no decorrer do jogo. A dublagem/áudio
  permanece em inglês porque o jogo não traz pacote de áudio PT-BR.
