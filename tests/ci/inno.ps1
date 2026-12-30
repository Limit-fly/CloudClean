# Install only the checksum-pinned compiler on a fresh Windows runner.
. "$PSScriptRoot/common.ps1"
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:LAB_ENVIRONMENT -ne 'github-hosted') { throw 'Hosted runner required' }
$setup=Join-Path $env:RUNNER_TEMP 'innosetup-7.1.1-x64.exe'
Get-LabDownload inno 'https://github.com/jrsoftware/issrc/releases/download/is-7_1_1/innosetup-7.1.1-x64.exe' $setup '8A5A6711C3766A6E5FB74F280BA0E3551E719CE94538D901FDBD1F8F9920B3F0'
$folder=Join-Path $env:GITHUB_WORKSPACE 'build\inno7'
$p=Start-Process -FilePath $setup -ArgumentList @('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART','/CURRENTUSER','/NOICONS','/SP-',"/DIR=""$folder""") -WindowStyle Hidden -PassThru -Wait
if ($p.ExitCode -or !(Test-Path "$folder/ISCC.exe")) { throw "Inno compiler install failed ($($p.ExitCode))" }
