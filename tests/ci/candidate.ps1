# SPDX-License-Identifier: GPL-3.0-only
# The CI SDK is a compatibility build. Never upload this private test bundle as a release.
. "$PSScriptRoot/common.ps1"
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:LAB_ENVIRONMENT -ne 'github-hosted') { throw 'Hosted runner required' }
$version=(Get-Item bin/CloudClean.exe).VersionInfo.FileVersion -replace '\.0$',''
if ($version -notmatch '^\d+\.\d+\.\d+$') { throw 'Invalid application version' }
$payload=New-Item -ItemType Directory -Path build/candidate/CloudClean -Force
Copy-Item bin/CloudClean.exe,bin/CloudClean.Update.exe,LICENSE,THIRD_PARTY.md -Destination $payload
Invoke-LabCommand deploy windeployqt @('--release','--no-translations','--no-system-d3d-compiler','--no-opengl-sw',"$payload/CloudClean.exe")
foreach ($file in 'platforms/qwindows.dll','imageformats/qjpeg.dll','imageformats/qico.dll','tls/qschannelbackend.dll','Qt6Network.dll') {
    if (!(Test-Path -LiteralPath "$payload/$file")) { throw "Missing $file" }
}
New-Item -ItemType Directory -Force dist | Out-Null
$archive="dist/CloudClean-$version-win64.zip"
Compress-Archive -LiteralPath $payload.FullName -DestinationPath $archive -Force
Write-LabLog candidate "version=$version ZIP sha256=$((Get-FileHash $archive).Hash)"
