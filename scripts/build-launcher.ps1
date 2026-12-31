# Compila o launcher nativo DeadToRightsLauncher.exe (Win32/C++20 + GDI+) com MinGW-w64 (g++ + windres).
# Uso: powershell -NoProfile -ExecutionPolicy Bypass -File scripts\build-launcher.ps1 [-Compiler <g++.exe>] [-Windres <windres.exe>] [-Output <exe>]
param(
    [string]$Compiler = '',
    [string]$Windres = '',
    [string]$Output = ''
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$launcher = Join-Path $root 'launcher'
$build = Join-Path $launcher 'build'
if (-not (Test-Path -LiteralPath $build)) { New-Item -ItemType Directory -Path $build -Force | Out-Null }

function Find-Tool {
    param([string]$Explicit, [string]$Name)
    if ($Explicit) {
        if (-not (Test-Path -LiteralPath $Explicit)) { throw "$Name não encontrado em: $Explicit" }
        return (Resolve-Path -LiteralPath $Explicit).Path
    }
    $candidates = @(
        (Join-Path 'C:\mingw64\mingw64\bin' "$Name.exe"),
        (Join-Path 'C:\msys64\mingw64\bin' "$Name.exe"),
        (Join-Path 'C:\mingw64\bin' "$Name.exe"),
        (Join-Path 'C:\msys64\ucrt64\bin' "$Name.exe")
    )
    foreach ($c in $candidates) { if (Test-Path -LiteralPath $c) { return $c } }
    $cmd = Get-Command "$Name.exe" -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw "Não encontrei $Name.exe. Instale o MinGW-w64 (g++ 13 ou mais novo) ou passe o caminho pelo parâmetro -$Name."
}

# Executa uma ferramenta nativa sem deixar o PowerShell 5.1 transformar stderr em exceção; devolve o código de saída.
function Invoke-Tool {
    param([string]$Exe, [string[]]$Arguments)
    $prev = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        & $Exe @Arguments 2>&1 | ForEach-Object { Write-Host "$_" }
        $code = $LASTEXITCODE
    }
    finally {
        $ErrorActionPreference = $prev
    }
    return $code
}

$cxx = Find-Tool -Explicit $Compiler -Name 'g++'
$rc = Find-Tool -Explicit $Windres -Name 'windres'
$binDir = Split-Path -Parent $cxx
$env:PATH = "$binDir;$env:PATH"

foreach ($asset in @('app.ico', 'art\base.png', 'art\trophies.png', 'data\trofeus_ptbr.tsv', 'app.manifest', 'resources.rc', 'runtime_embed.tsv', 'overlay_embed.tsv')) {
    if (-not (Test-Path -LiteralPath (Join-Path $launcher $asset))) { throw "Recurso ausente: launcher\$asset" }
}

$cxxFlags = @('-std=c++20', '-O2', '-DUNICODE', '-D_UNICODE', '-D_WIN32_WINNT=0x0601', '-Wall', '-Wextra', '-Wno-unused-parameter')
$objects = @()
foreach ($src in @('core.cpp', 'draw.cpp', 'pages.cpp', 'main.cpp')) {
    $in = Join-Path $launcher $src
    $obj = Join-Path $build ($src -replace '\.cpp$', '.o')
    Write-Host "[launcher] g++ -c $src"
    $code = Invoke-Tool -Exe $cxx -Arguments (@($cxxFlags) + @('-c', $in, '-o', $obj))
    if ($code -ne 0) { throw "Falha ao compilar $src (exit=$code)" }
    $objects += $obj
}

$resObj = Join-Path $build 'resources.res.o'
Write-Host '[launcher] windres resources.rc'
$code = Invoke-Tool -Exe $rc -Arguments @('-I', $launcher, '--input', (Join-Path $launcher 'resources.rc'), '--output', $resObj, '--output-format=coff')
if ($code -ne 0) { throw "Falha ao compilar launcher\resources.rc (exit=$code)" }
$objects += $resObj

# Runtime embutido (exe compilado do jogo + DLLs + TOML): opcional; so entra quando os
# arquivos existem em out\build\win-amd64\Release (o TOML limpo vem de config).
$embedTsv = Join-Path $launcher 'runtime_embed.tsv'
$embedLines = @()
$embedMissing = @()
foreach ($line in Get-Content -LiteralPath $embedTsv -Encoding UTF8) {
    $t = $line.Trim()
    if (-not $t -or $t.StartsWith('#')) { continue }
    $parts = $t.Split('|', 2)
    if ($parts.Count -ne 2) { continue }
    $id = $parts[0].Trim()
    $name = $parts[1].Trim()
    if ($name -ieq 'DeadToRightsRecomp.toml') {
        $src = Join-Path $root 'config\DeadToRightsRecomp.toml'
    } else {
        $src = Join-Path $root ('out\build\win-amd64\Release\' + $name)
    }
    if (-not (Test-Path -LiteralPath $src)) { $embedMissing += $name; continue }
    $embedLines += ('{0} RCDATA "{1}"' -f $id, ((Resolve-Path -LiteralPath $src).Path -replace '\\', '/'))
}
if ($embedMissing.Count -eq 0 -and $embedLines.Count -gt 0) {
    Write-Host ("[launcher] runtime embutido: {0} arquivos" -f $embedLines.Count)
    $embedRc = Join-Path $build 'runtime_embed.rc'
    $manifestPath = (Resolve-Path -LiteralPath $embedTsv).Path -replace '\\', '/'
    $content = @('// Gerado por scripts\build-launcher.ps1 (nao versionar)',
                 ('105 RCDATA "{0}"' -f $manifestPath)) + $embedLines
    Set-Content -LiteralPath $embedRc -Value $content -Encoding ASCII
    $embedObj = Join-Path $build 'runtime_embed.res.o'
    $code = Invoke-Tool -Exe $rc -Arguments @('-I', $launcher, '--input', $embedRc, '--output', $embedObj, '--output-format=coff')
    if ($code -ne 0) { throw "Falha ao compilar runtime_embed.rc (exit=$code)" }
    $objects += $embedObj
} else {
    Write-Host ("[launcher] runtime embutido: ausente ({0}); launcher sem runtime embutido" -f ($embedMissing -join ', '))
}

# Overlay de traducao PT-BR (opcional): .xen ja alinhados em traducao_ptbr\Packages\us.
$overlayTsv = Join-Path $launcher 'overlay_embed.tsv'
$overlayLines = @()
$overlayMissing = @()
foreach ($line in Get-Content -LiteralPath $overlayTsv -Encoding UTF8) {
    $t = $line.Trim()
    if (-not $t -or $t.StartsWith('#')) { continue }
    $parts = $t.Split('|', 2)
    if ($parts.Count -ne 2) { continue }
    $id = $parts[0].Trim()
    $name = $parts[1].Trim()
    $src = Join-Path $root ('traducao_ptbr\Packages\us\' + $name)
    if (-not (Test-Path -LiteralPath $src)) { $overlayMissing += $name; continue }
    $overlayLines += ('{0} RCDATA "{1}"' -f $id, ((Resolve-Path -LiteralPath $src).Path -replace '\\', '/'))
}
if ($overlayMissing.Count -eq 0 -and $overlayLines.Count -gt 0) {
    Write-Host ("[launcher] overlay embutido: {0} arquivos" -f $overlayLines.Count)
    $overlayRc = Join-Path $build 'overlay_embed.rc'
    $overlayManifest = (Resolve-Path -LiteralPath $overlayTsv).Path -replace '\\', '/'
    $content = @('// Gerado por scripts\build-launcher.ps1 (nao versionar)',
                 ('106 RCDATA "{0}"' -f $overlayManifest)) + $overlayLines
    Set-Content -LiteralPath $overlayRc -Value $content -Encoding ASCII
    $overlayObj = Join-Path $build 'overlay_embed.res.o'
    $code = Invoke-Tool -Exe $rc -Arguments @('-I', $launcher, '--input', $overlayRc, '--output', $overlayObj, '--output-format=coff')
    if ($code -ne 0) { throw "Falha ao compilar overlay_embed.rc (exit=$code)" }
    $objects += $overlayObj
} else {
    Write-Host ("[launcher] overlay embutido: ausente ({0}); launcher sem overlay embutido" -f ($overlayMissing -join ', '))
}

# O gcc do MinGW-w64 injeta automaticamente um default-manifest.o (manifest ID 1) em todo link.
# Como o nosso resources.rc já traz o manifesto (ID 1, com Common Controls 6 e DPI), os dois brigariam
# (".rsrc merge failure: multiple non-default manifests"). Criamos um default-manifest.o vazio em
# launcher\build e o colocamos à frente na busca com -B para que só o nosso manifesto seja embutido.
$noManifestSrc = Join-Path $build 'no-default-manifest.cpp'
$noManifestObj = Join-Path $build 'default-manifest.o'
Set-Content -LiteralPath $noManifestSrc -Value 'int dtr_no_default_manifest = 0;' -Encoding ASCII
$code = Invoke-Tool -Exe $cxx -Arguments @('-c', $noManifestSrc, '-o', $noManifestObj)
if ($code -ne 0) { throw "Falha ao preparar default-manifest.o vazio (exit=$code)" }

$out = if ($Output) { [System.IO.Path]::GetFullPath($Output) } else { Join-Path $root 'DeadToRightsLauncher.exe' }
$outDir = Split-Path -Parent $out
if ($outDir -and -not (Test-Path -LiteralPath $outDir)) { New-Item -ItemType Directory -Path $outDir -Force | Out-Null }
Write-Host "[launcher] link -> $out"
$linkArgs = @('-mwindows', '-municode', '-B', $build, '-static', '-static-libgcc', '-static-libstdc++', '-o', $out) + $objects + @('-lcomctl32', '-lcomdlg32', '-lshell32', '-lole32', '-luser32', '-lgdi32', '-ladvapi32', '-lgdiplus', '-lwinmm')
$code = Invoke-Tool -Exe $cxx -Arguments $linkArgs
if ($code -ne 0) { throw "Falha ao linkar o launcher (exit=$code)" }

$info = Get-Item -LiteralPath $out
Write-Host ("[launcher] OK: {0} ({1:N0} bytes)" -f $info.FullName, $info.Length)
exit 0
