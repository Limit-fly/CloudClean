# SPDX-License-Identifier: GPL-3.0-only
# Exercise both installer languages using a disposable, per-user installation.
# Skip if the real product is already installed for this account.
param([string]$PreviousSetup)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../..").Path
$key='HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Limit-fly.CloudClean_is1'
if (Test-Path -LiteralPath $key) { throw 'Use a clean Windows profile for this test.' }
$version=(Get-Item "$root/bin/CloudClean.exe").VersionInfo.FileVersion -replace '\.0$',''
$setup="$root/dist/CloudClean-$version-win64-setup.exe"
$lab=Join-Path $root ('build\install-'+[guid]::NewGuid().ToString('N'))
$target=Join-Path $lab 'CloudClean 测试'
$exe=Join-Path $target 'CloudClean.exe'
$fixture=Join-Path $lab 'sandbox'
New-Item -ItemType Directory -Path $fixture | Out-Null
$flags=@('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART')
function Install-TestBundle([string]$file,[string]$language) {
    $argsList=$flags+@('/NOCLOSEAPPLICATIONS','/NOICONS','/SP-',"/LANG=$language",
        "/DIR=""$target""","/LOG=""$lab\$language.log""")
    $p=Start-Process -FilePath $file -WindowStyle Hidden -ArgumentList $argsList -PassThru -Wait
    if ($p.ExitCode) { throw "Setup failed ($($p.ExitCode)) in $lab" }
    $entry=Get-ItemProperty -LiteralPath $key
    if ($entry.InstallLocation.TrimEnd('\') -ne $target -or !(Test-Path -LiteralPath $exe)) {
        throw 'Wrong install location'
    }
    "PASS $language setup $($entry.DisplayVersion)"
}
try {
    if ($PreviousSetup) {
        Install-TestBundle $PreviousSetup 'en'
        $before=(Get-Item $exe).VersionInfo.FileVersion
        if ([version]$before -ge [version]"$version.0") {throw 'Previous build expected'}
    } else { Install-TestBundle $setup 'en' }
    Set-Content -LiteralPath "$target\user-data.txt" -Value 'keep'
    Install-TestBundle $setup 'zh'
    if ((Get-FileHash $exe).Hash -ne (Get-FileHash "$root/bin/CloudClean.exe").Hash -or
        (Get-FileHash "$target/CloudClean.Update.exe").Hash -ne (Get-FileHash "$root/bin/CloudClean.Update.exe").Hash -or
        (Get-ItemProperty -LiteralPath $key).DisplayVersion -ne $version) {throw 'Upgrade mismatch'}
    if ((Get-Content -LiteralPath "$target\user-data.txt") -ne 'keep') {throw 'Upgrade changed user data'}
    $env:Path="$env:windir\System32;$env:windir"
    $p=Start-Process -FilePath $exe -ArgumentList @('--sandbox-root',"""$fixture""",'--open-page','7') -WindowStyle Hidden -PassThru
    [void]$p.WaitForInputIdle(12000)
    Start-Sleep -Seconds 3
    $p.Refresh()
    if ($p.HasExited -or !$p.Responding -or !$p.CloseMainWindow() -or !$p.WaitForExit(10000)) {
        throw 'Installed app failed launch/close'
    }
    'PASS upgrade, payload, settings launch without development Qt'
} finally {
    # Guard both registry and absolute location before invoking this test's uninstaller.
    if ((Test-Path -LiteralPath $key) -and
        (Get-ItemProperty -LiteralPath $key).InstallLocation.TrimEnd('\') -eq $target -and
        (Test-Path -LiteralPath "$target\unins000.exe")) {
        $u=Start-Process -FilePath "$target\unins000.exe" -ArgumentList $flags -WindowStyle Hidden -Wait -PassThru
        if ($u.ExitCode) {throw "Uninstall failed: $($u.ExitCode)"}
    }
}
if ((Test-Path -LiteralPath $key) -or (Test-Path -LiteralPath $exe) -or
    (Get-Content -LiteralPath "$target\user-data.txt") -ne 'keep' -or
    (Get-ChildItem -LiteralPath $target -Recurse -File).Count -ne 1) { throw 'Uninstall mismatch' }
'PASS uninstall and unrelated file retention'
