#Requires -Version 5.1
<#
.SYNOPSIS
  Instala o ambiente de compilação do Amplia no Windows (uma vez).

.DESCRIPTION
  Instala, via winget: Visual Studio 2022 Build Tools (workload C++), CMake, Python,
  Inno Setup 6 e Git. Depois clona e prepara o vcpkg, instala o aqtinstall e baixa o
  Qt 6.8 MSVC 2022 x64.

  É idempotente: o que já está instalado é pulado. Não pede senha além do UAC normal
  do winget; rode num terminal comum e aceite os avisos de elevação.

  Uso:
    powershell -ExecutionPolicy Bypass -File .\scripts\setup-windows.ps1
    # opcional: -QtVersion 6.8.3 -QtRoot C:\Qt -VcpkgRoot C:\vcpkg

  Depois dele: .\scripts\build-windows.ps1
#>
[CmdletBinding()]
param(
  [string]$QtVersion = "6.8.3",
  [string]$QtRoot = "C:\Qt",
  [string]$VcpkgRoot = "C:\vcpkg",
  [string]$PythonExe = "py"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)

function Say($msg) { Write-Host "`n== $msg" -ForegroundColor Cyan }
function Have($cmd) { return [bool](Get-Command $cmd -ErrorAction SilentlyContinue) }
function Winget($id, $extra = @()) {
  Say "winget: $id"
  # "winget.exe" explícito: a função Winget deste script tem o mesmo nome do
  # alias do winget e, sem o sufixo, o PowerShell chamaria a própria função.
  & winget.exe install --id $id --accept-package-agreements --accept-source-agreements --silent @extra
  if ($LASTEXITCODE -ne 0) { Write-Warning "winget $id saiu com $LASTEXITCODE (pode já estar instalado)" }
}

if (-not (Have "winget")) {
  throw "winget não encontrado. Atualize o 'App Installer' na Microsoft Store e rode de novo."
}

# --- Visual Studio 2022 Build Tools com o workload de C++ -------------------
# Só o Build Tools: não precisa do IDE inteiro para compilar, e ocupa bem menos.
$vsWhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$hasCpp = $false
if (Test-Path $vsWhere) {
  $inst = & $vsWhere -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
  $hasCpp = [bool]$inst
}
if ($hasCpp) {
  Say "Visual Studio com C++ já instalado — pulando"
} else {
  Winget "Microsoft.VisualStudio.2022.BuildTools" @(
    "--override",
    "--quiet --wait --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
  )
}

Winget "Kitware.CMake"
Winget "Git.Git"
Winget "JRSoftware.InnoSetup"
Winget "Python.Python.3.12"

# O processo não enxerga o PATH que os instaladores acabaram de gravar (a
# variável do sistema só vale para processos novos); recarrega para achar
# py/git/cmake no resto do script.
$env:PATH = [Environment]::GetEnvironmentVariable("PATH", "Machine") + ";" +
            [Environment]::GetEnvironmentVariable("PATH", "User")

# --- vcpkg -----------------------------------------------------------------
if (Test-Path (Join-Path $VcpkgRoot "vcpkg.exe")) {
  Say "vcpkg já está em $VcpkgRoot"
} else {
  Say "clonando o vcpkg em $VcpkgRoot"
  if (-not (Test-Path $VcpkgRoot)) { git clone --depth 1 https://github.com/microsoft/vcpkg $VcpkgRoot | Out-Null }
  & (Join-Path $VcpkgRoot "bootstrap-vcpkg.bat") -disableMetrics
}
$env:VCPKG_ROOT = $VcpkgRoot
[Environment]::SetEnvironmentVariable("VCPKG_ROOT", $VcpkgRoot, "User")
Say "VCPKG_ROOT = $VcpkgRoot (gravado no usuário)"

# --- Qt 6.8 (aqtinstall) ---------------------------------------------------
$qtDir = Join-Path $QtRoot "$QtVersion\msvc2022_64"
if (Test-Path (Join-Path $qtDir "bin\windeployqt.exe")) {
  Say "Qt $QtVersion já está em $qtDir"
} else {
  Say "baixando o Qt $QtVersion (aqtinstall)"
  $python = if (Have "py") { "py" } elseif (Have "python") { "python" } else { $null }
  if (-not $python) { throw "Python não encontrado no PATH; abra um terminal novo e rode de novo." }
  & $python -m pip install --upgrade aqtinstall
  & $python -m aqt install-qt windows desktop $QtVersion win64_msvc2022_64 -O $QtRoot
  if ($LASTEXITCODE -ne 0) { throw "aqtinstall falhou para o Qt $QtVersion" }
}

# --- Verificação -----------------------------------------------------------
Say "conferindo o ambiente"
$ok = $true
function Check($label, $scriptblock) {
  try { $v = & $scriptblock; Write-Host "  [ok] $label — $v" -ForegroundColor Green }
  catch { Write-Host "  [!!] $label — não encontrado" -ForegroundColor Red; $script:ok = $false }
}
Check "CMake"  { (cmake --version | Select-Object -First 1) }
Check "Git"    { (git --version) }
Check "vcpkg"  { (& (Join-Path $VcpkgRoot "vcpkg.exe") version | Select-Object -First 1) }
Check "Qt"     { if (Test-Path (Join-Path $qtDir "bin\windeployqt.exe")) { $qtDir } else { throw } }

# O Inno pode estar por usuário (winget sem elevação instala em LocalAppData) ou
# por máquina; devolve o primeiro ISCC.exe que existir de fato.
function Find-Iscc {
  $candidatos = @(
    (Get-Command "iscc.exe" -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty Source),
    "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
    "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
    "$env:ProgramFiles\Inno Setup 6\ISCC.exe"
  )
  $candidatos | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
}
Check "Inno"   { $iscc = Find-Iscc; if ($iscc) { $iscc } else { throw } }

if ($ok) {
  Write-Host "`nAmbiente pronto. Próximo passo:" -ForegroundColor Green
  Write-Host "  `$env:CMAKE_PREFIX_PATH = '$qtDir'" -ForegroundColor Green
  Write-Host "  `$env:VCPKG_ROOT = '$VcpkgRoot'" -ForegroundColor Green
  Write-Host "  .\scripts\build-windows.ps1" -ForegroundColor Green
} else {
  Write-Host "`nAlgo ficou faltando acima; abra um terminal novo (PATH atualiza) e rode de novo." -ForegroundColor Yellow
}
