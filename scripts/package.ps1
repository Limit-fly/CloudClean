# SPDX-License-Identifier: GPL-3.0-only
# Run after a release build in a Qt MinGW environment.
param([switch]$UseExistingBinaries)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$qt = (qmake -query QT_INSTALL_PREFIX).Trim()
$gcc = Split-Path (Split-Path (Get-Command g++.exe).Source)
# Recompiling after a signing request would silently replace the signed helper.
if (!$UseExistingBinaries) { & "$PSScriptRoot/build-updater.ps1" }
$exe = Get-Item "$root/bin/CloudClean.exe"
$version = $exe.VersionInfo.ProductVersion -replace '\.0$',''
if ($version -notmatch '^\d+\.\d+\.\d+$') { throw 'Missing application version' }
$stage = Join-Path $root ("build/package-" + [guid]::NewGuid().ToString('N'))
$app = Join-Path $stage CloudClean
$licenses = Join-Path $app licenses
New-Item -ItemType Directory $licenses -Force | Out-Null
Copy-Item -LiteralPath $exe.FullName,"$root/bin/CloudClean.Update.exe","$root/LICENSE","$root/THIRD_PARTY.md" -Destination $app
# Only deploy the image plugins used by CloudClean. The PDF and extended codecs are unnecessary.
windeployqt --release --no-translations --no-system-d3d-compiler --no-opengl-sw --exclude-plugins qpdf,qgif,qicns,qtga,qtiff,qwbmp,qwebp "$app/CloudClean.exe"
if ($LASTEXITCODE -ne 0) { throw 'Qt deployment failed' }
foreach ($required in 'platforms/qwindows.dll','imageformats/qico.dll','imageformats/qjpeg.dll','tls/qschannelbackend.dll','Qt6Network.dll') {
    if (!(Test-Path -LiteralPath "$app/$required")) { throw "Missing $required" }
}
foreach ($library in 'gcc','mingw-w64','winpthreads') {
    Copy-Item -LiteralPath "$gcc/licenses/$library" -Destination $licenses -Recurse
}
foreach ($module in 'qtbase','qtsvg') {
    Copy-Item -LiteralPath "$qt/sbom/$module-6.12.0.spdx" -Destination $licenses
}
$lgpl = "$root/build/legal/LGPL-3.0"
if (!(Test-Path -LiteralPath $lgpl)) {
    New-Item -ItemType Directory "$root/build/legal" -Force | Out-Null
    Invoke-WebRequest https://www.gnu.org/licenses/lgpl-3.0.txt -OutFile $lgpl
}
Copy-Item -LiteralPath $lgpl -Destination $licenses
New-Item -ItemType Directory "$root/dist" -Force | Out-Null
$archive = "$root/dist/CloudClean-$version-win64.zip"
Compress-Archive -LiteralPath $app -DestinationPath $archive -CompressionLevel Optimal -Force
Get-FileHash $archive
Write-Output $app
