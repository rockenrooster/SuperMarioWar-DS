$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path

# Locate 7-Zip
$sevenZip = (Get-Command "7z" -ErrorAction SilentlyContinue).Source
if (-not $sevenZip) {
    foreach ($p in @("${env:ProgramFiles}\7-Zip\7z.exe", "${env:ProgramFiles(x86)}\7-Zip\7z.exe")) {
        if (Test-Path $p) { $sevenZip = $p; break }
    }
}
if (-not $sevenZip) { throw "7-Zip not found. Install it from https://7-zip.org." }

$snapshotName = "SuperMarioWar-source_{0:yyyy-MM-dd_HHmmss}" -f (Get-Date)
$outDir = Join-Path $root "artifacts\snapshots"
New-Item -ItemType Directory -Force $outDir | Out-Null

$zipPath = Join-Path $outDir "$snapshotName.zip"

& $sevenZip a -tzip $zipPath `
    (Join-Path $root "src") `
    (Join-Path $root "game") `
    (Join-Path $root "assets") `
    (Join-Path $root "mk") `
    (Join-Path $root "docs") `
    (Join-Path $root "tools") `
    (Join-Path $root "tests") `
    (Join-Path $root "build.ps1") `
    (Join-Path $root "snapshot.ps1") `
    (Join-Path $root "Makefile") `
    (Join-Path $root ".gitignore") `
    (Join-Path $root "README.md") `
    -xr!"__pycache__" -bso0 -bsp0 -bb0

if ($LASTEXITCODE -ne 0) { throw "7-Zip failed with exit code $LASTEXITCODE." }

$info = Get-Item $zipPath
"{0,-50} {1,15:N0} bytes" -f $info.Name, $info.Length
$info.FullName
