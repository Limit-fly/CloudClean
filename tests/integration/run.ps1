# SPDX-License-Identifier: GPL-3.0-only
# Only run on newly allocated GitHub VMs. Never install on the developer's desktop.
$ErrorActionPreference = 'Stop'
$env:QT_FORCE_STDERR_LOGGING = '1'
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:LAB_ENVIRONMENT -ne 'github-hosted') { throw 'Hosted runner required' }
$cases = @(
    @('normal','Flow Launcher','Flow-Launcher/Flow.Launcher/releases/download/v1.19.5/Flow-Launcher-Setup.exe','DDB90B892185B5179AB9DE89A92B703AD998B12E86CEF8A32E71B948E9E7D666','--silent'),
    @('quiet','ScreenToGif','NickeManarin/ScreenToGif/releases/download/2.41.1/ScreenToGif.2.41.1.Setup.x64.msi','BDE8F006F87CB11F0B0C45229FA1809D311F880010DFA7F20A8E54CFDF8989FC','/qn'),
    @('inno','ShareX','ShareX/ShareX/releases/download/v17.1.0/ShareX-17.1.0-setup.exe','0067F0F63F3185A225865D32D9F29984354710F2C1C0259635EC1205CBDF59D2','/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /ALLUSERS'),
    @('force','Greenshot','greenshot/greenshot/releases/download/v1.3.290/Greenshot-INSTALLER-1.3.290-RELEASE.exe','31280716268043CA0596AC2D5DDDD103432EB42A4366DCFD5E59F506FEFC24AE','/VERYSILENT /SUPPRESSMSGBOXES /NORESTART')
)
$failed = @()
foreach ($case in $cases) {
    $mode,$name,$asset,$digest,$arg = $case
    try {
        Write-Host "::group::$name $mode"
        & ./bin/removal_integration.exe $mode --preflight
        if ($LASTEXITCODE) { throw "Preflight failed $LASTEXITCODE" }
        $file = Join-Path $env:RUNNER_TEMP ($asset.Split('/')[-1])
        Invoke-WebRequest "https://github.com/$asset" -OutFile $file -MaximumRetryCount 2
        if ((Get-FileHash $file).Hash -ne $digest) { throw 'Installer digest mismatch' }
        if ($mode -eq 'quiet') { $arg = "/i ""$file"" /qn /norestart"; $file = 'msiexec.exe' }
        $p = Start-Process $file -ArgumentList $arg -WindowStyle Hidden -PassThru
        if (!$p.WaitForExit(90000) -or $p.ExitCode -ne 0) { throw "Installer failed $($p.ExitCode)" }
        $binary = switch ($mode) {
            'normal' { "$env:LOCALAPPDATA\FlowLauncher\Update.exe" }
            'quiet' { "$env:ProgramFiles\ScreenToGif\ScreenToGif.exe" }
            'inno' { "$env:ProgramFiles\ShareX\ShareX.exe" }
            'force' { "$env:ProgramFiles\Greenshot\Greenshot.exe" }
        }
        if ($mode -eq 'force' -and !(Test-Path -LiteralPath $binary)) {
            $binary = "${env:ProgramFiles(x86)}\Greenshot\Greenshot.exe"
        }
        $installed = Test-Path -LiteralPath $binary
        Write-Host "Installer succeeded, expected binary $binary present=$installed"
        if (!$installed) { throw "Expected primary binary missing" }
        if ($mode -in 'force','inno') {
            # The upstream installers launch the app automatically. Only close that exact new
            # binary in this disposable VM, after checking the production protection.
            Start-Sleep -Seconds 3
            $launched = Get-Process -Name $name -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $binary }
            if ($launched) {
                & ./bin/removal_integration.exe $mode --running
                if ($LASTEXITCODE) { throw 'Running app safeguard failed' }
                $launched | Stop-Process -Force
                Start-Sleep -Seconds 2
            }
        }
        & ./bin/removal_integration.exe $mode
        if ($LASTEXITCODE) { throw "Verification failed $LASTEXITCODE" }
        for ($i = 0; $i -lt 20 -and (Test-Path -LiteralPath $binary); $i++) { Start-Sleep -Milliseconds 250 }
        if (!$installed -or (Test-Path -LiteralPath $binary)) { throw "Check installed binary path $binary" }
        Write-Host "$name $mode PASSED"
        Add-Content $env:GITHUB_STEP_SUMMARY "- $name ($mode) passed"
    } catch {
        Write-Host "::error::$name $($_.Exception.Message)"
        $failed += $name
    } finally { Write-Host '::endgroup::' }
}
if ($failed.Count) { throw "Failed products $failed" }
