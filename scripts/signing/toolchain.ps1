# SPDX-License-Identifier: GPL-3.0-only
# Never sign the Qt 6.8 compatibility bundle or restore a shared compiler cache.
. "$PSScriptRoot/../../tests/ci/common.ps1"
$base='https://download.qt.io/online/qtsdkrepository/windows_x86/desktop'
$prefix='qt6_6120/qt6_6120_mingw/qt.qt6.6120.win64_mingw/6.12.0-0-202609280346'
$suffix='-Windows-Windows_11_24H2-Mingw-Windows-Windows_11_24H2-X86_64.7z'
$archives=@{
    mingw=@('tools_mingw1310/qt.tools.win64_mingw1310/13.1.0-202407240918mingw1310.7z','a7b502294a903b64fccd4a41ba39f48d3f6c9a5ece167f0cfaeac920d15b344f')
    qtbase=@("${prefix}qtbase$suffix",'3356346505113242a4f7c0b09ba46188424ee7938232166655f794c28a3477fc')
    qtsvg=@("${prefix}qtsvg$suffix",'8dd193d39e21395f8fcb802f543f6e43e13a5caf5dd6f94cab731a53c598496a')
    qttools=@("${prefix}qttools$suffix",'e3de8f2cf8746be88fbeec08993575744dbe3d6ccc532f3b59777938fc03bd94')
}
$root=Join-Path $env:RUNNER_TEMP 'release-sdk'
foreach ($name in $archives.Keys) {
    $path="$env:RUNNER_TEMP/$name.7z"
    Get-LabDownload $name "$base/$($archives[$name][0])" $path $archives[$name][1]
    Invoke-LabCommand "extract-$name" 7z @('x','-y',"-o$root",$path)
}
# Online Installer may relocate extracted modules. Resolve only within these verified archives.
function Find-SdkBin([string]$Name) {
    $found=@(Get-ChildItem -LiteralPath $root -Recurse -File -Filter $Name)
    if ($found.Count -ne 1) { throw "Expected one $Name in $root, found $($found.Count)" }
    Write-LabLog toolchain $found[0].FullName
    return $found[0].DirectoryName
}
$qt=Find-SdkBin qmake.exe
$tools=Find-SdkBin mingw32-make.exe
foreach ($file in "$qt\qmake.exe","$qt\windeployqt.exe","$qt\lrelease.exe","$tools\mingw32-make.exe") {
    if (!(Test-Path $file)) { throw "Missing $file" }
}
@('[Paths]','Prefix=..') | Set-Content "$qt\qt.conf" -Encoding ascii
$tools >> $env:GITHUB_PATH
$qt >> $env:GITHUB_PATH
Get-LabDownload lgpl 'https://www.gnu.org/licenses/lgpl-3.0.txt' (Join-Path (New-Item -ItemType Directory -Force build/legal) 'LGPL-3.0') 'E3A994D82E644B03A792A930F574002658412F62407F5FEE083F2555C5F23118'
