# Update the single attached Space Pro with the locally signed build.
[CmdletBinding(SupportsShouldProcess)]
param()
$ErrorActionPreference='Stop'
$adb="$PSScriptRoot/../../.tools/platform-tools/adb.exe"
if (!(Test-Path $adb)) { $adb="$PSScriptRoot/../.tools/platform-tools/adb.exe" }
if (!(Test-Path $adb)) { $adb=(Get-Command adb.exe -ErrorAction Stop).Source }
$apk="$PSScriptRoot/PalmUniverse.apk"
if (!(Test-Path $apk)) { throw "First run native/build.ps1" }
$targets=@(& $adb devices -l | ForEach-Object {
    if ($_ -match '^(\S+)\s+device\s+.*\bmodel:B3110\b') { $Matches[1] }
})
if ($targets.Count -ne 1) {throw "Expected exactly one authorized PICO B3110. Found $($targets.Count)."}
$device=$targets[0]
if ($PSCmdlet.ShouldProcess('PICO Space Pro','Install and launch Palm Universe')) {
    & $adb -s $device install --no-incremental -r $apk
    if ($LASTEXITCODE -ne 0) {throw 'Installation failed. The existing install has not been removed.'}
    & $adb -s $device shell am start -W -n com.euds.palmuniverse/.UniverseActivity
    if ($LASTEXITCODE -ne 0) {throw 'Launch failed'}
}
