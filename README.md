# Dead to Rights: Retribution — Recomp PC

Recompilação nativa para PC de **Dead to Rights: Retribution** (Xbox 360) feita com
[ReXGlue](https://github.com/rexglue) 0.15.0, acompanhada de um **launcher nativo em
Português do Brasil** (Win32 + GDI+, sem Electron/WebView) e de uma ferramenta de
**tradução PT-BR** para os textos do jogo.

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
  compilado, as 20 DLLs do SDK ReXGlue/SDL3/Tracy e o `DeadToRightsRecomp.toml` limpo de
  `config/` (22 arquivos, 83.222.196 bytes). Na primeira execução em uma pasta sem o
  runtime externo, o launcher extrai tudo para `%LOCALAPPDATA%\DeadToRightsRecomp\runtime`
  (via arquivo `.tmp` + `MoveFileEx`), sem nunca sobrescrever o TOML do jogador; nas
  execuções seguintes só regrava o que estiver ausente ou com tamanho diferente. O TOML
  extraído é o perfil de baixo consumo limpo; o overlay de tradução é ativado nele em
  seguida (veja abaixo). Se `out\build\win-amd64\Release\DeadToRightsRecomp.exe` existir
  ao lado do jogo, ele é usado e nada é extraído.
- **Overlay de tradução embutido**: o launcher também empacota os 13 `.xen` do overlay
  PT-BR (IDs 301–313, manifesto `overlay_embed.tsv` no ID 106; 684.800 bytes no total).
  Ao identificar a raiz do jogo, o launcher extrai/atualiza os arquivos em
  `<raiz>\traducao_ptbr\Packages\us` (compara o conteúdo; só regrava se ausente ou
  diferente) e grava `title.game_vfs_overlay = "<raiz>\\traducao_ptbr"` no TOML na
  primeira execução, deixando o overlay **ativo por padrão**. O botão **Ativar overlay ao
  iniciar o jogo** liga/desliga e persiste a escolha em `DeadToRightsLauncher.ini`
  (`[prefs] overlay=0/1`); com `overlay=0` o launcher não reativa o overlay. Launcher
  final: **86.508.854 bytes**, SHA-256
  `53593976608de68d3812591957338e1796734e266b672bbe640210f160b094ce`.
- **Gráficos**: fullscreen, resolução, driver (D3D12/Vulkan), VSync, limite de FPS,
  escala de renderização, anisotrópico, MSAA 2x, shaders assíncronos, half-pixel, tearing,
  botão **Aplicar perfil de baixo consumo**, salvar/recarregar. Tudo é gravado no
  `DeadToRightsRecomp.toml` ao lado do executável do jogo.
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
- **Tradução**: escolha do idioma do kernel (`runtime.kernel.user_language`:
  English = 1, Português — Brasil = 9, Automático = 0), ativação do overlay
  (`title.game_vfs_overlay`) e status honesto da tradução.
- Consumo em repouso medido: **31,3 ms de CPU em 5 s** (0,63% de um núcleo),
  ~26 MB de working set.

### Jogo recompilado

- Recompilação estática com ReXGlue 0.15.0; código gerado em `generated/default`
  (fora do git, regenerável com `rexglue codegen`).
- **Overlay de gráficos no jogo** (tecla **F10**, `src/GraphicsOverlay.cpp`): edita as
  configurações do SDK pelo próprio registro de settings.
- **Sem exigência de AVX/AVX2/AVX-512**: `CMakeLists.txt` aplica
  `-mno-avx -mno-avx2 -mno-avx512f` aos alvos `DeadToRightsRecomp`,
  `DeadToRightsRecomp_common` e `DeadToRightsRecomp_recompiled` (piso SSE4.1).
  - Auditoria do executável gerado com `llvm-objdump`: **13.390.901 instruções
    inspecionadas, 0 instruções VEX**, 0 usos de `ymm`/`zmm`.
  - As DLLs do SDK ReXGlue usam AVX apenas depois de checar a CPU via CPUID.
- **Perfil de baixo consumo** em `config/DeadToRightsRecomp.toml`: fullscreen, modo de
  vídeo padrão 1280×720 a 60 Hz (`resolution = ""`), VSync, limite de 60 FPS, escala 1×1,
  sem anisotropia/MSAA/shaders assíncronos/tearing, teclado/mouse desligado e
  `user_language = 9`.

### Tradução PT-BR

| Parte | Status |
| --- | --- |
| Launcher (UI, mensagens, abas) | 100% em PT-BR |
| 50 troféus (nomes, descrições, ícones) | 100% em PT-BR |
| Textos do jogo (`tools/traduzir_ptbr.py`) | **Parcial por estrutura, ativa por padrão**: 1.362 das 3.803 strings traduzidas cabem no slot original (1.728 ocorrências em 13 arquivos, overlay embutido no launcher); as demais ficam em inglês |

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
4. Aplica a tradução **in-place estrita** por padrão, somente quando o texto em PT-BR
   cabe no mesmo slot UTF-16 do original (atualiza `len` do registro e preenche o resto
   do slot com zeros). Textos que não cabem permanecem em inglês.
   - `--repack` (experimental, opt-in): repactua o pool de strings de cada tabela dentro
     da mesma região (atualiza `f0`/`f1` dos registros e reaproveita o NUL das strings
     vizinhas para registros vazios), aplicando também traduções maiores que o slot.
5. Recompacta apenas o stream zlib 1 (nível 9), atualiza o tamanho comprimido no
   cabeçalho e **recalcula o padding de zeros para alinhar o início do stream 2 e o fim
   do arquivo a 16 bytes**, como em todos os 27 `.xen` originais. O stream 2 comprimido é
   copiado byte a byte; só o padding muda de tamanho quando `comp1` muda. Reconstruir os
   27 originais sem alterações com essa rotina reproduz os arquivos byte a byte.
6. Grava somente os `.xen` modificados em `traducao_ptbr/Packages/us/` e o relatório
   `traducao_ptbr/relatorio_ptbr.json`.

Como gerar e ativar:

```powershell
python -X utf8 tools\traduzir_ptbr.py                  # Google Translate (padrao)
python -X utf8 tools\traduzir_ptbr.py --backend bing   # Bing (fallback; usado no overlay atual)
# opcoes: --offline (so cache), --dry-run (estatisticas), --workers N, --max-retries N,
#         --no-batch, --repack (experimental), --out PASTA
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
> novo `w_main_world.xen` do overlay põe o stream 2 em `0x620E0` e fecha em 538.704 bytes
> (alinhado). O overlay inteiro foi regenerado e validado estruturalmente offline; a
> inicialização em jogo com o overlay corrigido **não foi testada** (ordem de não abrir o
> jogo).

**Status real da tradução do jogo:** parcial e não validada em gameplay. As 3.803
strings elegíveis foram traduzidas (3.801 chaves distintas no cache, 0 sem tradução):
**1.362 cabem no slot original** (1.728 ocorrências em 13 arquivos = 34,5% dos 5.009
registros com texto), 414 são idênticas ao inglês (nomes próprios etc.) e **2.027 não
cabem** no slot (tradução mais longa que o original) e permanecem em inglês. O overlay
estrito foi validado byte a byte (slots, `len`, cabeçalho, stream 2 byte a byte, padding
e cauda alinhados a 16), e `game/Packages/us` não foi alterado. A tradução foi obtida via
**Bing Translator** (`--backend bing`, 3.268 strings em 315 tarefas, 0 falhas, ~320 s)
porque o Google Translate bloqueou as requisições com **HTTP 429** durante a geração; a
qualidade da tradução automática não foi revisada. O modo experimental `--repack` eleva a
cobertura para **1.985 ocorrências** (+257, +14,9%) repactuando 4 tabelas, com validação
estrutural offline OK, mas **não foi validado em gameplay** e não é o overlay ativado
por padrão.

## Estrutura do repositório

```
CMakeLists.txt                  projeto ReXGlue (jogo) + flags sem AVX
CMakePresets.json               presets originais do ReXGlue
DeadToRightsRecomp_manifest.toml
config/DeadToRightsRecomp.toml  perfil de baixo consumo (modelo)
src/                            codigo host do jogo (app, overlay F10, hooks)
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

**Pasta portátil com os assets:** `Desktop\Nova pasta` tem o launcher autocontido, a
pasta `Dead to Rights Retribution\` com os arquivos originais (`Default.xex`) e o overlay
extraído em `traducao_ptbr\`. O launcher identifica a pasta local (`Pronto para jogar •
<pasta>`), extrai o runtime embutido para `%LOCALAPPDATA%\DeadToRightsRecomp\runtime`,
grava `root_dir=Desktop\Nova pasta` no INI, extrai o overlay para a pasta local e grava
`game_vfs_overlay = "<Desktop\Nova pasta>\traducao_ptbr"` no TOML do runtime. O runtime
extraído é idêntico byte a byte ao de `out\build\win-amd64\Release` (TOML limpo de
`config/`); o TOML do jogador depois recebe só o caminho do overlay.

## Estado verificado

- **Verificado**: build do launcher e do jogo (EXIT=0); testes funcionais do launcher por
  mensagens de janela (`PostMessage`) — abas, alternância de gráficos/controles, gravação
  do TOML, perfil de baixo consumo, troféus (desbloquear/bloquear/todos/zerar, som,
  persistência INI), idioma 1↔9, toggle de overlay (liga/desliga/religa gravando
  `game_vfs_overlay`), modal Sobre, minimizar/maximizar e **JOGAR** (processo do jogo
  iniciado com `--game_data_root` e encerrado em seguida); launcher copiado sozinho para
  uma pasta sem projeto: busca automática em `<disco>:\DeadToRightsRecomp` encontra
  `E:\DeadToRightsRecomp`, grava `[jogo] root_dir` no INI e **JOGAR** inicia o jogo sem
  diálogo (inclusive após reiniciar o launcher); com a busca automática desativada no
  teste anterior, status orientando o seletor, **JOGAR** abrindo o seletor de pasta,
  cancelamento sem efeito, escolha de `E:\DeadToRightsRecomp` iniciando o jogo,
  `[jogo] root_dir` gravado no INI, pasta lembrada após reiniciar e preservada ao
  alternar o som; botão **Selecionar jogo** na aba Início: abre o seletor a qualquer
  momento, cancelar mantém a pasta, pasta válida mostra `Pasta do jogo: E:\DeadToRightsRecomp`,
  pasta inválida mostra o caminho no aviso e reabre o seletor (sem abrir o jogo nesse
  teste); launcher portátil (31/12/2026, sem abrir o jogo): pasta com runtime +
  `game\Default.xex` mostra `Pronto para jogar • <raiz>`, pasta com runtime mas sem
  `Default.xex` mostra `Coloque os arquivos do jogo em game\ (falta Default.xex).` e
  **JOGAR** não inicia, `Default.xex` direto na raiz também é identificado, pasta só
  com o jogo mostra `Jogo identificado, mas falta o executável compilado.`, launcher
  sozinho encontra `E:\DeadToRightsRecomp` e grava o INI, pasta local com jogo tem
  prioridade sobre INI e seletor aceita `<pasta>\game` normalizando para `<pasta>`;
  runtime embutido (31/12/2026, sem abrir o jogo): build gerou launcher de 85.820.414
  bytes (SHA-256 `83f8ae91ade9cc857a23b5ccb51943c2a74ce8195b266f86763f2bcb4a32cb94`) com
  22 arquivos embutidos; em pasta local com `Dead to Rights Retribution\Default.xex` a
  primeira execução extraiu 22 arquivos (83.222.196 bytes) com 0 diferenças de SHA-256
  em relação às fontes (`DeadToRightsRecomp.exe` SHA-256
  `40598b280ed2cb4aafc87c82b410deca0ca6b2fd3b5369c69edcaa953f3d10cd`); a segunda
  execução não regravou o exe (timestamp igual) e preservou um TOML editado; o launcher
  em `E:\DeadToRightsRecomp` usou o runtime externo e não extraiu nada; `Desktop\Nova
  pasta` mostrou `Pronto para jogar • Desktop\Nova pasta` e o cache real em
  `%LOCALAPPDATA%` ficou com os 22 arquivos íntegros; em todos os testes
  `jogo_aberto=False`; overlay embutido + alinhamento (31/12/2026, sem abrir o jogo):
  novo build gerou launcher de **86.508.854 bytes** (SHA-256
  `53593976608de68d3812591957338e1796734e266b672bbe640210f160b094ce`) com 22 arquivos de
  runtime + 13 `.xen` do overlay (IDs 301–313, manifesto 106); em pasta temporária com
  `Dead to Rights Retribution\Default.xex` a primeira execução extraiu 22 arquivos de
  runtime + 13 `.xen` idênticos em SHA-256 ao overlay do repositório, gravou
  `game_vfs_overlay = "<raiz>\\traducao_ptbr"` no TOML e `root_dir=<raiz>` no INI; a
  segunda execução não regravou overlay nem TOML (mtimes iguais); o botão da aba
  Tradução (clique por `PostMessage`) desligou (`game_vfs_overlay = ""`, `overlay=0`),
  religou (`overlay=1`) e o estado desligado persistiu após reiniciar sem forçar
  reativação; o launcher do repositório usou o runtime externo sem extrair runtime e
  manteve o overlay local (13 arquivos íntegros) gravando o caminho no TOML do projeto;
  `Desktop\Nova pasta` recebeu o novo launcher, extraiu os 13 `.xen` idênticos ao
  repositório e o TOML real em `%LOCALAPPDATA%` passou a apontar para
  `Desktop\Nova pasta\traducao_ptbr`; em todos esses testes `jogo_aberto=False`; correção
  do alinhamento: os 25 `.xen` com stream (os 2 stubs não têm stream) reconstruídos sem
  mudanças com o novo `rebuild_xen` ficaram byte a byte idênticos aos originais; o
  overlay regenerado (13 arquivos, 1.728 ocorrências) tem todos os 13 arquivos com
  tamanho múltiplo de 16, padding de zeros, somente `comp1` alterado no cabeçalho,
  stream 2 comprimido idêntico ao original e, no `w_main_world.xen` (538.704 bytes),
  stream 2 em `0x620E0` (alinhado); `verify_overlay_final` passou (slots, `len`, stream
  2, cauda e 1.728 ocorrências); testes de inicialização do jogo (31/12/2026, antes da
  correção): sem overlay renderiza a logo Namco, overlay vazio e cópias idênticas dos 13
  `.xen` renderizam, overlay antigo com `w_main_world.xen` modificado deixa tela preta e
  os 12 stringtables chegam à logo Namco; auditoria AVX do executável
  (0 instruções VEX); ferramenta de tradução: execução online via Bing (3.268 strings,
  0 falhas, cache completo com 3.801 chaves), geração do overlay estrito (13 arquivos,
  1.728 ocorrências) e validação byte a byte de slots, `len`, cabeçalho, stream 2 e
  cauda; roundtrip sem mudanças OK nos `.xen` reais; `--repack` experimental validado
  byte a byte offline (4 tabelas repactadas, 1.985 ocorrências); retomada por cache e
  tratamento de HTTP 429 testados.
- **Não verificado**: clique físico com mouse real (a sessão estava em outro app
  fullscreen; os testes usaram mensagens equivalentes), inicialização do jogo a partir
  do runtime extraído em `%LOCALAPPDATA%\DeadToRightsRecomp\runtime`, inicialização do
  jogo com o overlay corrigido (a ordem vigente é não abrir o jogo; o overlay antigo
  quebrou o boot por causa do stream 2 desalinhado, a correção foi validada só offline e
  ainda não foi testada em execução), validação do overlay de tradução em gameplay,
  validação do modo `--repack` em gameplay e qualidade/revisão da tradução automática;
  a tradução do jogo é parcial por limitação estrutural (2.027 strings traduzidas não
  cabem no slot).
