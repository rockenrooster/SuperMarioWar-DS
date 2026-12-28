# Makes the key that signs the Android version. Once: phones only accept an update that is signed with the
# same key, so it refuses if there is one already. Keep a copy of the folder keys\ somewhere safe.
$ErrorActionPreference = 'Stop'
$keys = Join-Path $PSScriptRoot '..\..\keys'
if (Test-Path "$keys\android.properties") { throw 'There is a key already. It must never be replaced.' }
New-Item -ItemType Directory -Force $keys | Out-Null
$secret = -join ((1..32) | ForEach-Object { '{0:x}' -f (Get-Random -Maximum 16) })
$tool = if ($env:JAVA_HOME) { Join-Path $env:JAVA_HOME 'bin\keytool.exe' } else { 'keytool' }
$ErrorActionPreference = 'Continue'                    # keytool talks on the error stream
& $tool -genkeypair -keystore "$keys\android.keystore" -storetype PKCS12 -storepass $secret -keypass $secret -alias supermariowar -keyalg RSA -keysize 4096 -validity 20000 -dname 'CN=Super Mario War port' 2>$null
if ($LASTEXITCODE) { throw 'keytool failed' }
"file=android.keystore`npassword=$secret`nalias=supermariowar" | Set-Content "$keys\android.properties" -Encoding ascii
'The key is in keys\ (not in git).'
