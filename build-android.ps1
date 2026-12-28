# Builds the Android version.  .\build-android.ps1 [-Release] [-Data] [-Emulator]
#   -Release   signed with the key in keys\ -> builds\SuperMarioWar.apk; else a debug build -> builds\SuperMarioWar-debug.apk
#   -Data      convert the original's data again (done by itself the first time)
#   -Emulator  also for x86_64, the emulator's processor (debug only)
# Needs the Android SDK with NDK 27.2.12479018 and CMake 3.22.1, a JDK 17, and for the data what build.ps1 needs.
param([switch]$Release, [switch]$Data, [switch]$Emulator)
$ErrorActionPreference = 'Stop'
function Step([scriptblock]$what, [string]$name) { & $what; if ($LASTEXITCODE) { throw "$name failed" } }
if (-not $env:ANDROID_HOME) { $env:ANDROID_HOME = Join-Path $env:LOCALAPPDATA 'Android\Sdk' }
Push-Location $PSScriptRoot
try {
    if ($Data -or -not (Test-Path 'builds\android\smw.pak')) {
        if (-not (Test-Path 'builds\data\data.pak')) {
            Step { python tools\assets\fetch.py } 'getting the original'
            Step { python tools\assets\pack.py --raw } 'converting the pictures'
        }
        Step { make -C tests/host -j12 --output-sync=target } 'the PC build'
        Step { python tools\assets\pack.py --android } 'converting the data'
    }
    if ($Release -and -not (Test-Path 'keys\android.properties')) { throw 'keys\android.properties is missing: tools\android\release-key.ps1 makes the key once' }
    $config = if ($Release) { 'release' } else { 'debug' }
    $abis = if ($Emulator -and -not $Release) { 'arm64-v8a,x86_64' } else { 'arm64-v8a' }
    Push-Location android
    try { Step { .\gradlew.bat -q --console=plain "assemble$config" "-Pabis=$abis" } 'the build' } finally { Pop-Location }
    $to = if ($Release) { 'builds\SuperMarioWar.apk' } else { 'builds\SuperMarioWar-debug.apk' }
    Copy-Item "android\app\build\outputs\apk\$config\app-$config.apk" $to -Force
    Get-Item $to | Select-Object Name, Length, LastWriteTime
} finally { Pop-Location }
