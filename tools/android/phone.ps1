# The shared test phone. Other sessions use it at the same time, so:
#  - every adb command names it, and nothing device-wide is touched (settings, volume, logs, the adb server);
#  - one lock file for all projects (30 minutes); a foreign app in front may be another session at work: wait;
#  - only the test copy dev.supermariowar.game.debug is started or stopped, muted, and Home is pressed when done.
# Its serial number stays out of git: tools\android\phone.local.ps1 has  $PHONE = '<ro.serialno>'
#   tools\android\phone.ps1 -Do free|lock|unlock|serial|home [-WaitSeconds n]
param([Parameter(Mandatory)][ValidateSet('free', 'lock', 'unlock', 'serial', 'home')][string]$Do, [int]$WaitSeconds = 0)
. "$PSScriptRoot\phone.local.ps1"
$sdk = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { Join-Path $env:LOCALAPPDATA 'Android\Sdk' }
$adb = Join-Path $sdk 'platform-tools\adb.exe'
$lock = "D:\Stuff\DevFolder\Android_Games\Raveform\captures\locks\$PHONE.lock"
$serial = $null
foreach ($l in @(& $adb devices)) {
    if ($l -match '^(.+?)\t+device$') { $c = $Matches[1]; if ($c -eq $PHONE -or "$(& $adb -s $c shell getprop ro.serialno 2>$null)".Trim() -eq $PHONE) { $serial = $c; break } }
}
if (-not $serial) { throw 'the phone is not connected' }
function Get-Busy {
    if (Test-Path $lock) {
        $owner = "$(Get-Content $lock -ErrorAction SilentlyContinue)"
        if ($owner -notlike 'supermariowar*' -and ((Get-Date) - (Get-Item $lock).LastWriteTime).TotalMinutes -lt 30) { return "locked by '$owner'" }
    }
    $front = "$((& $adb -s $serial shell "dumpsys activity activities | grep -E 'topResumedActivity|mResumedActivity'") | Select-Object -First 1)"
    $launcher = (((& $adb -s $serial shell 'cmd package resolve-activity --brief -a android.intent.action.MAIN -c android.intent.category.HOME') | Select-Object -Last 1) -split '/')[0].Trim()
    if ($front -match 'u0 ([\w\.]+)/' -and $Matches[1] -notin @($launcher, 'com.android.settings', 'com.android.systemui') -and $Matches[1] -notlike 'dev.supermariowar.game*') { return "in front: '$($Matches[1])'" }
    ''
}
switch ($Do) {
    'serial' { $serial }
    'free'   { $b = Get-Busy; if ($b) { "busy ($b)" } else { 'free' } }
    'lock'   {
        $deadline = (Get-Date).AddSeconds($WaitSeconds)
        while ($true) { $b = Get-Busy; if (-not $b) { break }; if ((Get-Date) -ge $deadline) { throw "the phone is busy: $b" }; Start-Sleep 10 }
        "supermariowar $(Get-Date -Format s)" | Set-Content $lock
        & $adb -s $serial shell input keyevent KEYCODE_WAKEUP | Out-Null
        'locked'
    }
    'unlock' { if ((Test-Path $lock) -and "$(Get-Content $lock)" -like 'supermariowar*') { Remove-Item $lock -Force; 'unlocked' } }
    'home'   { & $adb -s $serial shell input keyevent KEYCODE_HOME | Out-Null }
}
