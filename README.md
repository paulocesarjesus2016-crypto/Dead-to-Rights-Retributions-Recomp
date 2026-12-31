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
- **JOGAR** executa
  `out\build\win-amd64\Release\DeadToRightsRecomp.exe --game_data_root="<raiz>\game"`.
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
  - Progresso persistido em `DeadToRightsLauncher.ini`, ao lado do launcher.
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
| Textos do jogo (`tools/traduzir_ptbr.py`) | **Parcial por design**; ferramenta pronta, overlay depende de executar a ferramenta com internet |

O script `tools/traduzir_ptbr.py` (Python 3, somente biblioteca padrão):

1. Lê os `.xen` de `game/Packages/us` (nunca altera `game/`).
2. Localiza as tabelas de strings (13 pacotes com tabelas: 23 tabelas, 5.309 registros,
   5.009 com texto, **3.827 strings únicas**; 2 pacotes stub vazios são ignorados).
3. Traduz as strings únicas via Google Translate (`translate_a/single`), com cache em
   `tools/.cache/traducao_ptbr.json`, removendo `U+200B` e mascarando os glifos
   `U+E000..U+E0FF` como `{G0}`..`{G255}` (validados na volta).
4. Aplica a tradução **in-place**, somente quando o texto em PT-BR cabe no mesmo slot
   UTF-16 do original (atualiza `len` do registro e preenche o resto do slot com zeros).
   Textos que não cabem permanecem em inglês — não há relocação de offsets nesta versão.
5. Recompacta apenas o stream zlib 1 (nível 9), atualiza o tamanho comprimido no
   cabeçalho e preserva stream 2, padding e cauda byte a byte.
6. Grava somente os `.xen` modificados em `traducao_ptbr/Packages/us/` e o relatório
   `traducao_ptbr/relatorio_ptbr.json`.

Como gerar e ativar:

```powershell
python -X utf8 tools\traduzir_ptbr.py
# opcoes: --offline (so cache), --dry-run (estatisticas), --workers N, --max-retries N
```

Depois, na aba **Tradução** do launcher, ative **Ativar overlay ao iniciar o jogo**
(grava `title.game_vfs_overlay = "<raiz>\\traducao_ptbr"`).

**Status real da tradução do jogo:** parcial e não validada em gameplay. Com as 338
traduções que ficaram em cache durante o desenvolvimento, 97 strings únicas (116
ocorrências, em 7 arquivos) couberam no slot original — cerca de 29% das traduções
disponíveis; o restante não cabe sem compactar os pools de strings. Durante o
empacotamento desta versão o endpoint público do Google passou a responder **HTTP 429**
(limite de requisições), então **nenhum overlay completo foi gerado** em `traducao_ptbr/`.
O script retoma de onde parou pelo cache: basta rodá-lo de novo quando a rede permitir.
A qualidade da tradução automática não foi revisada.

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
`-Compiler <g++.exe>`, `-Windres <windres.exe>`.

### 4. Executar

```powershell
.\DeadToRightsLauncher.exe
```

O launcher detecta a raiz subindo a partir da própria pasta até encontrar
`out\build\win-amd64\Release\DeadToRightsRecomp.exe` (ou `CMakeLists.txt`). Ele pode
ficar na raiz do projeto ou em `launcher\build\`.

## Estado verificado

- **Verificado**: build do launcher e do jogo (EXIT=0); testes funcionais do launcher por
  mensagens de janela (`PostMessage`) — abas, alternância de gráficos/controles, gravação
  do TOML, perfil de baixo consumo, troféus (desbloquear/bloquear/todos/zerar, som,
  persistência INI), idioma 1↔9, toggle de overlay, modal Sobre, minimizar/maximizar e
  **JOGAR** (processo do jogo iniciado com `--game_data_root` e encerrado em seguida);
  auditoria AVX do executável (0 instruções VEX); ferramenta de tradução em modo offline
  (116 ocorrências em 7 arquivos, validação byte a byte de slots, `len`, cabeçalho e
  stream 2) e tratamento de HTTP 429 com retomada por cache.
- **Não verificado**: clique físico com mouse real (a sessão estava em outro app
  fullscreen; os testes usaram mensagens equivalentes), validação do overlay de tradução
  em gameplay (o jogo não foi reaberto após a geração do overlay) e tradução completa
  (bloqueada por HTTP 429; limitação de tamanho é estrutural nesta versão).
