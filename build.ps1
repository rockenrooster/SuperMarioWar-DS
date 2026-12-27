# Builds SuperMarioWar.nds with devkitPro.  .\build.ps1 [-Clean] [-Run]
param([switch]$Clean, [switch]$Run)
$ErrorActionPreference = 'Stop'
$pro = if ($env:DEVKITPRO -and (Test-Path $env:DEVKITPRO)) { $env:DEVKITPRO } else { 'C:\devkitPro' }
$unix = '/' + $pro.Substring(0, 1).ToLower() + ($pro.Substring(2) -replace '\\', '/')
$env:DEVKITPRO = $unix
$env:DEVKITARM = "$unix/devkitARM"
$env:PATH = "$pro\msys2\usr\bin;$pro\tools\bin;$pro\devkitARM\bin;$env:PATH"
Push-Location $PSScriptRoot
try {
    if ($Clean) { make clean }
    make -j8 --output-sync=target
    if ($LASTEXITCODE) { throw 'build failed' }
    Get-Item SuperMarioWar.nds | Select-Object Name, Length, LastWriteTime
} finally { Pop-Location }
if ($Run) { python (Join-Path $PSScriptRoot 'tools\emu\play.py') }
