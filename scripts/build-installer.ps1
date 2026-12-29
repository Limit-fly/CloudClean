# SPDX-License-Identifier: GPL-3.0-only
# Package an existing portable release in a single, per-user Windows installer.
param(
    [string]$Compiler = "$PSScriptRoot/../build/inno7/ISCC.exe",
    [string]$Archive
)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
if (!(Test-Path -LiteralPath $Compiler)) { $Compiler=(Get-Command ISCC.exe).Source }
if (!$Archive) {
    $current=(Get-Item "$root/bin/CloudClean.exe").VersionInfo.FileVersion -replace '\.0$',''
    $Archive="$root/dist/CloudClean-$current-win64.zip"
}
$stage=Join-Path $root ("build/installer-"+[guid]::NewGuid().ToString('N'))
Expand-Archive -LiteralPath $Archive -DestinationPath $stage
$payload=Join-Path $stage 'CloudClean'
$version=(Get-Item "$payload/CloudClean.exe").VersionInfo.FileVersion -replace '\.0$',''
if ($version -notmatch '^\d+\.\d+\.\d+$' -or
    (Split-Path -Leaf $Archive) -ne "CloudClean-$version-win64.zip") { throw 'Unexpected bundle version' }
foreach ($file in 'CloudClean.Update.exe','Qt6Core.dll','platforms/qwindows.dll','imageformats/qjpeg.dll','LICENSE') {
    if (!(Test-Path -LiteralPath "$payload/$file")) { throw "Incomplete portable archive: $file" }
}
& $Compiler /Qp "/DVersion=$version" "/DPayload=$payload" "$PSScriptRoot/CloudClean.iss"
if ($LASTEXITCODE) { throw "ISCC failed: $LASTEXITCODE" }
Get-FileHash "$root/dist/CloudClean-$version-win64-setup.exe"
