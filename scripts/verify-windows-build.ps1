<#
.SYNOPSIS
  Confere o que o build-windows.ps1 deixou: staging, DLLs, instalador e hashes.

.DESCRIPTION
  Roda depois de scripts\build-windows.ps1 (ou do CI do Windows). Verifica:
   - dist\windows\Amplia: amplia.exe presente, plugins do Qt (platform/qwindows.dll),
     DLLs que o exe carrega (Qt 6, FFmpeg, SQLite, TagLib);
   - dist\Amplia-<versao>-x86_64-setup.exe presente e com tamanho plausivel;
   - a linha correspondente em dist\SHA256SUMS tem o hash certo;
   - a versao gravada nos recursos do exe (1.3.3);
   - opcionalmente (sem -SkipInstall) instala em silencio numa pasta temporaria,
     confere o ProgID HKCU\Software\Classes\Amplia.AudioFile, desinstala e confere
     que sumiu. A instalacao e por usuario, sem UAC.

  Sai com codigo != 0 se qualquer verificacao falhar.

.PARAMETER Root
  Raiz do projeto. Padrao: a pasta acima de scripts\.

.PARAMETER Version
  Versao esperada (padrao 1.3.3).

.PARAMETER SkipInstall
  Nao testa instalar/desinstalar o instalador.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\scripts\verify-windows-build.ps1
  powershell -ExecutionPolicy Bypass -File .\scripts\verify-windows-build.ps1 -SkipInstall
#>
[CmdletBinding()]
param(
    [string]$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path,
    [string]$Version = '1.3.3',
    [switch]$SkipInstall
)

$ErrorActionPreference = 'Stop'

$failures = New-Object System.Collections.Generic.List[string]

function Check {
    param([bool]$Ok, [string]$Message, [string]$Detail = '')
    $line = "  {0,-5} {1}" -f ($(if ($Ok) { 'ok' } else { 'FALHA' })), $Message
    if ($Detail) { $line += "  ($Detail)" }
    if ($Ok) { Write-Host $line -ForegroundColor Green }
    else {
        Write-Host $line -ForegroundColor Red
        $failures.Add($Message + $(if ($Detail) { " ($Detail)" } else { '' }))
    }
}

$staging    = Join-Path $Root 'dist\windows\Amplia'
$exe        = Join-Path $staging 'amplia.exe'
$setup      = Join-Path $Root ("dist\Amplia-{0}-x86_64-setup.exe" -f $Version)
$sums       = Join-Path $Root 'dist\SHA256SUMS'
$progId     = 'HKCU:\Software\Classes\Amplia.AudioFile'

Write-Host "Amplia $Version - verificando o build" -ForegroundColor Cyan
Write-Host "raiz: $Root"

# 1. staging do windeployqt
Write-Host "`n[1] staging (dist\windows\Amplia)"
Check (Test-Path $exe) 'amplia.exe existe'
if (Test-Path $exe) {
    $item = Get-Item $exe
    Check ($item.Length -gt 2MB) 'amplia.exe com tamanho plausivel' ("{0:N1} MB" -f ($item.Length / 1MB))
    $fileVersion = $item.VersionInfo.FileVersion
    Check ($fileVersion -like "$Version*") 'versao nos recursos do exe' $fileVersion

    $expected = @(
        '*Qt6Core*.dll', '*Qt6Gui*.dll', '*Qt6Widgets*.dll', '*Qt6Network*.dll',
        '*avcodec-*.dll', '*avformat-*.dll', '*avutil-*.dll',
        '*sqlite3*.dll', 'tag.dll', 'tag_c.dll'
    )
    foreach ($pattern in $expected) {
        $found = @(Get-ChildItem $staging -Filter $pattern -File)
        Check ($found.Count -ge 1) "DLL presente: $pattern" ($(if ($found.Count) { $found[0].Name } else { 'nao achei' }))
    }
    Check (Test-Path (Join-Path $staging 'platforms\qwindows.dll')) 'plugin de plataforma qwindows.dll'
    $testExes = @(Get-ChildItem $staging -Filter '*-test.exe' -File)
    Check ($testExes.Count -eq 0) 'nenhum *-test.exe no staging' ($testExes.Name -join ', ')
}

# 2. instalador e hash
Write-Host "`n[2] instalador"
Check (Test-Path $setup) 'instalador existe'
if (Test-Path $setup) {
    $size = (Get-Item $setup).Length
    Check ($size -gt 5MB) 'instalador com tamanho plausivel' ("{0:N1} MB" -f ($size / 1MB))
}
if ((Test-Path $setup) -and (Test-Path $sums)) {
    $name = Split-Path $setup -Leaf
    $line = Get-Content $sums | Where-Object { $_ -match [regex]::Escape($name) } | Select-Object -First 1
    if ($line) {
        $expectedHash = ($line -split '\s+')[0].ToLowerInvariant()
        $actualHash = (Get-FileHash $setup -Algorithm SHA256).Hash.ToLowerInvariant()
        Check ($expectedHash -eq $actualHash) 'SHA256SUMS bate com o instalador' $name
    } else {
        Check $false 'SHA256SUMS tem a linha do instalador' $name
    }
} else {
    Check (Test-Path $sums) 'dist\SHA256SUMS existe'
}

# 3. instalacao silenciosa e ProgID
if (-not $SkipInstall) {
    Write-Host "`n[3] instalar/desinstalar em silencio"
    $target = Join-Path $env:TEMP ('amplia-verify-' + [guid]::NewGuid().ToString('N').Substring(0, 8))
    try {
        $p = Start-Process -FilePath $setup -ArgumentList @(
            '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/SP-',
            ('/DIR="' + $target + '"')
        ) -PassThru -Wait
        Check ($p.ExitCode -eq 0) 'instalador terminou com 0' ("codigo " + $p.ExitCode)
        $installedExe = Join-Path $target 'amplia.exe'
        Check (Test-Path $installedExe) 'amplia.exe instalado no destino'
        Check (Test-Path $progId) 'ProgID Amplia.AudioFile no HKCU'
        $ext = Get-ItemProperty 'HKCU:\Software\Classes\Amplia.AudioFile\shell\open\command' -ErrorAction SilentlyContinue
        Check ($null -ne $ext) 'comando de abertura registrado'

        $unins = Join-Path $target 'unins000.exe'
        Check (Test-Path $unins) 'desinstalador unins000.exe presente'
        if (Test-Path $unins) {
            $u = Start-Process -FilePath $unins -ArgumentList @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART') -PassThru -Wait
            Start-Sleep -Seconds 2
            Check ($u.ExitCode -eq 0) 'desinstalador terminou com 0' ("codigo " + $u.ExitCode)
            Check (-not (Test-Path $installedExe)) 'amplia.exe removido pelo desinstalador'
            Check (-not (Test-Path $progId)) 'ProgID removido pelo desinstalador'
        }
    } catch {
        Check $false 'teste de instalacao' $_.Exception.Message
    } finally {
        if (Test-Path $target) { Remove-Item $target -Recurse -Force -ErrorAction SilentlyContinue }
    }
}

# O instalador de teste pode apagar o atalho da Area de Trabalho ao desinstalar.
# Reconstroi sempre no fim, apontando para o staging verificado.
$desktop = [Environment]::GetFolderPath('Desktop')
$shortcutPath = Join-Path $desktop 'Amplia.lnk'
if (Test-Path $shortcutPath) { Remove-Item $shortcutPath -Force }
$shell = New-Object -ComObject WScript.Shell
$shortcut = $shell.CreateShortcut($shortcutPath)
$shortcut.TargetPath = $exe
$shortcut.WorkingDirectory = Split-Path $exe
$shortcut.IconLocation = ($exe + ',0')
$shortcut.Save()
Write-Host "`n[4] atalho da Area de Trabalho"
Write-Host "  ok    $shortcutPath -> $exe" -ForegroundColor Green

# 4. resumo
Write-Host "`nresumo: $($failures.Count) falha(s)"
if ($failures.Count -gt 0) {
    $failures | ForEach-Object { Write-Host ("  - " + $_) -ForegroundColor Red }
    exit 1
}
Write-Host 'tudo certo' -ForegroundColor Green
exit 0
