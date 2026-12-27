# Builds SuperMarioWar.nds.  .\build.ps1 [-Data] [-Clean] [-Run]
#   -Data   convert the original's graphics, maps, music and sounds again (done by itself the first time)
# Needs devkitPro (devkitARM, calico, libnds, libfat), and for the data: git, Python 3 with
# Pillow, numpy and lz4, ffmpeg, and a g++ for Windows on PATH.
param([switch]$Data, [switch]$Clean, [switch]$Run)
$ErrorActionPreference = 'Stop'
$pro = if ($env:DEVKITPRO -and (Test-Path $env:DEVKITPRO)) { $env:DEVKITPRO } else { 'C:\devkitPro' }
$unix = '/' + $pro.Substring(0, 1).ToLower() + ($pro.Substring(2) -replace '\\', '/')
$env:DEVKITPRO = $unix
$env:DEVKITARM = "$unix/devkitARM"
$env:PATH = "$pro\msys2\usr\bin;$pro\tools\bin;$pro\devkitARM\bin;$env:PATH"
function Step([scriptblock]$what, [string]$name) { & $what; if ($LASTEXITCODE) { throw "$name failed" } }
Push-Location $PSScriptRoot
try {
    if ($Clean) { make clean }
    if ($Data -or -not (Test-Path 'builds\nitro\data.pak')) {
        Step { python tools\assets\fetch.py } 'getting the original'
        Step { python tools\assets\pack.py --raw } 'converting the pictures'
        Step { make -C tests/host -j16 --output-sync=target } 'the PC build'
        Step { python tools\assets\pack.py } 'converting the data'
    }
    Step { make -j16 --output-sync=target } 'the build'
    Get-Item SuperMarioWar.nds | Select-Object Name, Length, LastWriteTime
} finally { Pop-Location }
if ($Run) { python (Join-Path $PSScriptRoot 'tools\emu\play.py') }
