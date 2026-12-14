#Requires -Version 5.1
<#
.SYNOPSIS
  Compila o Amplia no Windows e monta o instalador (.exe do Inno Setup).

.DESCRIPTION
  Um comando só, para o spike e para a CI:

    .\scripts\build-windows.ps1

  Pré-requisitos (ver docs/WINDOWS.md):
    * Visual Studio 2022 com "Desktop development with C++"
    * CMake >= 3.25
    * Qt 6.8 MSVC 2022 64 bits (aqt ou instalador)
    * VCPKG_ROOT apontando para um vcpkg clonado
    * Inno Setup 6 instalado (iscc.exe no PATH ou em Program Files)

  O que ele faz: vcpkg instala ffmpeg/taglib/sqlite3/cppwinrt no próprio projeto
  (vcpkg_installed), o CMake compila em build\windows, o windeployqt copia as DLLs e
  plugins do Qt para dist\windows\Amplia, as DLLs do vcpkg vão junto e o Inno Setup
  gera dist\Amplia-<versão>-x86_64-setup.exe.

  NADA aqui foi executado ainda no Windows: é o roteiro do spike (D-172). O primeiro
  login no Windows deve rodar isto e nos dizer onde quebra.
#>
[CmdletBinding()]
param(
  [string]$BuildDir = "build\windows",
  [string]$DistDir  = "dist\windows\Amplia",
  [string]$Config   = "RelWithDebInfo",
  [switch]$SkipVcpkg,
  [switch]$SkipInstaller
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root

function Need($name, $value, $hint) {
  if (-not $value) { throw "$name não definido. $hint" }
}

function Get-SignTool {
  $cmd = Get-Command signtool.exe -ErrorAction SilentlyContinue
  if ($cmd) { return $cmd.Source }
  $pf86 = ${env:ProgramFiles(x86)}
  if ($pf86) {
    $kits = Join-Path $pf86 'Windows Kits\10\bin'
    if (Test-Path $kits) {
      $candidate = Get-ChildItem $kits -Recurse -Filter signtool.exe -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -match '\\x64\\signtool\.exe$' } |
        Sort-Object FullName -Descending | Select-Object -First 1
      if ($candidate) { return $candidate.FullName }
    }
  }
  return $null
}

function Sign-File([string]$path) {
  if (-not $env:AMPLIA_SIGN_CERT) { return }
  $signtool = Get-SignTool
  if (-not $signtool) { throw "signtool.exe não encontrado; instale o Windows SDK" }
  $signArgs = @('sign', '/fd', 'SHA256', '/a', '/f', $env:AMPLIA_SIGN_CERT)
  if ($env:AMPLIA_SIGN_PASS) { $signArgs += @('/p', $env:AMPLIA_SIGN_PASS) }
  $timestamp = $env:AMPLIA_SIGN_TIMESTAMP_URL
  if (-not $timestamp) { $timestamp = 'http://timestamp.digicert.com' }
  $signArgs += @('/tr', $timestamp, '/td', 'SHA256', $path)
  & $signtool @signArgs
  if ($LASTEXITCODE -ne 0) { throw "signtool falhou para $path" }
}

Need "VCPKG_ROOT" $env:VCPKG_ROOT "Clone o vcpkg e rode `$env:VCPKG_ROOT = 'C:\vcpkg'`."
Need "Qt6" $env:CMAKE_PREFIX_PATH "Aponte CMAKE_PREFIX_PATH para a pasta do Qt (ex.: C:\Qt\6.8.0\msvc2022_64)."

# Versão do app vem do CMakeLists (fonte única): project(Amplia VERSION x.y.z)
$versionLine = Select-String -Path "CMakeLists.txt" -Pattern 'project\(Amplia VERSION ([0-9.]+)' | Select-Object -First 1
if (-not $versionLine) { throw "Não achei project(Amplia VERSION ...) no CMakeLists.txt" }
$version = $versionLine.Matches[0].Groups[1].Value
Write-Host "Amplia $version" -ForegroundColor Cyan

# vcpkg em modo manifesto instala no próprio projeto (vcpkg_installed/), não em
# C:\vcpkg\installed. O CMake também precisa apontar para essa pasta: sem isso o
# toolchain reinstala tudo dentro de build\ e o ffmpeg compila duas vezes.
$vcpkgInstalled = Join-Path $root "vcpkg_installed"

if (-not $SkipVcpkg) {
  Write-Host "vcpkg: instalando dependências (x64-windows)..." -ForegroundColor Cyan
  & "$env:VCPKG_ROOT\vcpkg.exe" install --triplet x64-windows --x-manifest-root="$root"
  if ($LASTEXITCODE -ne 0) { throw "vcpkg install falhou" }
}

Write-Host "configurando CMake em $BuildDir..." -ForegroundColor Cyan
cmake -S . -B $BuildDir -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows `
  -DVCPKG_INSTALLED_DIR="$vcpkgInstalled" `
  -DCMAKE_PREFIX_PATH="$env:CMAKE_PREFIX_PATH"
if ($LASTEXITCODE -ne 0) { throw "configure falhou" }

Write-Host "compilando ($Config)..." -ForegroundColor Cyan
cmake --build $BuildDir --config $Config --parallel
if ($LASTEXITCODE -ne 0) { throw "build falhou" }

# O exe do app sai em build\windows\src\ui\<Config>\amplia.exe (multi-config do VS
# coloca cada alvo na pasta dele), não em build\windows\<Config>. Procura e pega o
# mais recente.
$exe = Get-ChildItem $BuildDir -Recurse -Filter "amplia.exe" -ErrorAction SilentlyContinue |
  Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $exe) { throw "não achei amplia.exe em $BuildDir" }
$exe = $exe.FullName

Write-Host "montando $DistDir..." -ForegroundColor Cyan
if (Test-Path $DistDir) { Remove-Item -Recurse -Force $DistDir }
New-Item -ItemType Directory -Path $DistDir -Force | Out-Null
Copy-Item $exe $DistDir

# Qt: plugins (platforms, imageformats, styles) e as DLLs base.
$windeploy = Join-Path $env:CMAKE_PREFIX_PATH "bin\windeployqt.exe"
if (-not (Test-Path $windeploy)) { throw "windeployqt não encontrado em $windeploy" }
# PowerShell 5.1 transforma stderr de executável nativo em erro terminante com
# ErrorActionPreference=Stop (o windeployqt avisa de dxcompiler.dll/dxil.dll mesmo
# quando termina bem). Deixa o aviso passar e decide pelo código de saída.
$deployErrorAction = $ErrorActionPreference
$ErrorActionPreference = 'Continue'
try {
  & $windeploy --release --no-translations --compiler-runtime --dir $DistDir $exe 2>&1 |
    ForEach-Object { Write-Host $_ }
  $deployExit = $LASTEXITCODE
} finally {
  $ErrorActionPreference = $deployErrorAction
}
if ($deployExit -ne 0) { throw "windeployqt falhou ($deployExit)" }

# vcpkg: traz as DLLs das dependências (ffmpeg, taglib, sqlite3) para o lado do exe.
$vcpkgBin = Join-Path $vcpkgInstalled "x64-windows\bin"
if (-not (Test-Path $vcpkgBin)) { $vcpkgBin = Join-Path $env:VCPKG_ROOT "installed\x64-windows\bin" }
if (Test-Path $vcpkgBin) {
  Get-ChildItem $vcpkgBin -Filter *.dll | ForEach-Object { Copy-Item $_.FullName $DistDir -Force }
} else {
  Write-Warning "sem $vcpkgBin — o app vai depender das DLLs do vcpkg no PATH"
}

# Testes e ferramentas que não devem ir no instalador.
Get-ChildItem $DistDir -Filter "*-test.exe" | Remove-Item -Force

# Assinatura: quando houver certificado, é aqui (signtool). Sem ele, o SmartScreen
# mostra "editor desconhecido" — aviso conhecido desta versão (ver docs/EMPACOTAMENTO.md).
if ($env:AMPLIA_SIGN_CERT) {
  Sign-File (Join-Path $DistDir "amplia.exe")
}

if (-not $SkipInstaller) {
  $iscc = Get-Command iscc.exe -ErrorAction SilentlyContinue
  if (-not $iscc) {
    # O Inno Setup pode ter sido instalado por usuário (LocalAppData) ou por
    # máquina (Program Files), conforme o winget rodou elevado ou não.
    $candidates = @(
      "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
      "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
      "$env:ProgramFiles\Inno Setup 6\ISCC.exe"
    )
    $candidate = $candidates | Where-Object { Test-Path $_ } | Select-Object -First 1
    if ($candidate) { $iscc = Get-Item $candidate } else {
      throw "Inno Setup 6 não encontrado (iscc.exe). Instale de https://jrsoftware.org/isdl.php"
    }
  }
  Write-Host "gerando instalador..." -ForegroundColor Cyan
  # Get-Command devolve CommandInfo (tem .Source); Get-Item devolve FileInfo (.FullName).
  $isccPath = if ($iscc -is [System.Management.Automation.CommandInfo]) { $iscc.Source } else { $iscc.FullName }
  & $isccPath "/DMyAppVersion=$version" "/DSourceDir=$root\$DistDir" "packaging\windows\amplia.iss"
  if ($LASTEXITCODE -ne 0) { throw "Inno Setup falhou" }
  Sign-File (Join-Path $root "dist\Amplia-$version-x86_64-setup.exe")
  Write-Host "pronto: dist\Amplia-$version-x86_64-setup.exe" -ForegroundColor Green
}

# Portatil: o mesmo staging, com marcador portable.txt, compactado em zip. Sem instalador
# e sem ProgID no registro; dados, INI e cache ficam em "data" ao lado do exe.
$portableZip = "dist\Amplia-$version-x86_64-portable.zip"
if (Test-Path $portableZip) { Remove-Item $portableZip -Force }
$portableStage = Join-Path ([IO.Path]::GetTempPath()) ("amplia-portable-" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $portableStage -Force | Out-Null
$portableSrc = Join-Path $root $DistDir
Copy-Item (Join-Path $portableSrc "*") $portableStage -Recurse
Set-Content -Path (Join-Path $portableStage "portable.txt") -Value "portable" -Encoding ASCII
Compress-Archive -Path (Join-Path $portableStage "*") -DestinationPath $portableZip
Remove-Item -Recurse -Force $portableStage
Write-Host "portatil: $portableZip" -ForegroundColor Green
# Hash para o SHA256SUMS do release (mesmo formato do build Linux).
$artifacts = Get-ChildItem "dist" -Filter "Amplia-$version-x86_64*" -File
Remove-Item "dist\SHA256SUMS" -ErrorAction SilentlyContinue
foreach ($a in $artifacts) {
  $hash = (Get-FileHash $a.FullName -Algorithm SHA256).Hash.ToLower()
  "{0}  {1}" -f $hash, $a.Name | Add-Content "dist\SHA256SUMS"
}
Write-Host "artefatos em dist\ e hashes em dist\SHA256SUMS" -ForegroundColor Green

# Atalho da Area de Trabalho: remove o anterior e cria um novo apontando para o
# executavel recem-gerado. Fica no fim para nao ser removido por instalacao de teste.
$desktop = [Environment]::GetFolderPath('Desktop')
$shortcutPath = Join-Path $desktop 'Amplia.lnk'
if (Test-Path $shortcutPath) { Remove-Item $shortcutPath -Force }
$shell = New-Object -ComObject WScript.Shell
$shortcut = $shell.CreateShortcut($shortcutPath)
$shortcut.TargetPath = Join-Path $root 'dist\windows\Amplia\amplia.exe'
$shortcut.WorkingDirectory = Split-Path $shortcut.TargetPath
$shortcut.IconLocation = ($shortcut.TargetPath + ',0')
$shortcut.Save()
Write-Host "atalho: $shortcutPath" -ForegroundColor Green
