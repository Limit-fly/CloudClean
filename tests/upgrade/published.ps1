# SPDX-License-Identifier: GPL-3.0-only
# Exercise an unmodified, previously published ZIP on a fresh Windows VM only.
. "$PSScriptRoot/../ci/common.ps1"
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:LAB_ENVIRONMENT -ne 'github-hosted' -or
    $env:GITHUB_REPOSITORY -ne 'Limit-fly/CloudClean') { throw 'Hosted release lab required' }

$site='https://github.com/Limit-fly/CloudClean/releases/download'
$lab=Join-Path $env:RUNNER_TEMP ('published-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $lab | Out-Null
$latest=Invoke-RestMethod 'https://api.github.com/repos/Limit-fly/CloudClean/releases/latest' -MaximumRetryCount 2 -RetryIntervalSec 4 -TimeoutSec 30
if ($latest.tag_name -notmatch '^v(\d+\.\d+\.\d+)$') { throw 'No stable target version' }
$target=$Matches[1]
if ($env:EXPECTED_TAG -and $latest.tag_name -ne $env:EXPECTED_TAG) { throw 'Latest release differs from event' }
# Pin the original client to its published ZIP digest. Before a release,
# a manual run exercises the previous pair of public versions.
$from='1.12.1'
$digest='EECC70D221ACD8B8DE3BD5CD25FCB62D13865D13416A03E1730154C5AB0352C5'
if ($env:PREVIOUS_VERSION -or $env:PREVIOUS_DIGEST) {
    if ($env:PREVIOUS_VERSION -notmatch '^\d+\.\d+\.\d+$' -or
        $env:PREVIOUS_DIGEST -notmatch '^[0-9a-f]{64}$') { throw 'Invalid previous release metadata' }
    $from=$env:PREVIOUS_VERSION
    $digest=$env:PREVIOUS_DIGEST
} elseif ($target -eq '1.12.1') {
    $from='1.12.0'
    $digest='AF0C5A85346AE413F3DF3EAF8A16A429C284472F8AC8EC693E297445482A82B9'
} elseif ($target -eq '1.12.0') {
    $from='1.11.2'
    $digest='12521ABB85D720295FADEEAA90E8E9E1C51D98223189A4ADAD0B9FA28FBE284E'
} elseif ($target -eq '1.11.2') {
    $from='1.11.1'
    $digest='619CAA9A7FD97A1D00A80967FD76FF768D4007B7E6E13E5F79B00962932C8BE2'
} elseif ($target -eq '1.11.1') {
    $from='1.11.0'
    $digest='6A217B44F780BF6BAAC62C04D0B87648FF1D400C96B85939D7EB47398F1C55A8'
} elseif ($target -eq '1.11.0') {
    $from='1.10.1'
    $digest='1440BBBCFE1B7996CAFD5883742181B1757C366AE4B1CEFBB8AD28E64796AA6D'
} elseif ($target -eq '1.10.1') {
    $from='1.10.0'
    $digest='E8598D50C78F48E115118161F3947D8012F84DA9D078A7F7D63D7DCD024B78CF'
} elseif ($target -eq '1.10.0') {
    $from='1.9.0'
    $digest='79D29FA54A9803E3E95FD8011DEB19CC3A59F9FB6334FA6E4DCD35B63500772D'
} elseif ($target -eq '1.9.0') {
    $from='1.8.0'
    $digest='A5D2E1CA9A459445087AC779A784BA7FADF43569837937C95421452BB8EDF3FF'
}
if ([version]$from -ge [version]$target) { throw 'Expected a newer public release' }
Write-LabLog versions "Official portable ZIP $from -> $target"
Get-LabDownload original "$site/v$from/CloudClean-$from-win64.zip" "$lab/previous.zip" $digest
Expand-Archive -LiteralPath "$lab/previous.zip" -DestinationPath "$lab/previous"
$dir=(Resolve-Path "$lab/previous/CloudClean").Path
$exe=Join-Path $dir 'CloudClean.exe'
if ((Get-Item $exe).VersionInfo.FileVersion -ne "$from.0") { throw 'Unexpected original version' }
$fixture=Join-Path $dir 'user-file.txt'
Set-Content -LiteralPath $fixture -Value 'preserve this file'
$prefs=Join-Path $env:APPDATA 'CloudClean\CloudClean'
if (Test-Path -LiteralPath $prefs) { throw 'Expected a clean application profile' }
New-Item -ItemType Directory -Path $prefs | Out-Null
$ini=Join-Path $prefs 'settings.ini'
Set-Content -LiteralPath $ini -Encoding ascii -Value @('[General]','language=en','[updates]','optIn=true')
$before=(Get-FileHash $ini).Hash
$env:QT_ACCESSIBILITY='1'
$env:QT_FORCE_STDERR_LOGGING='1'
Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes

# Only invoke a button in the exact test process. Never send global keyboard/mouse input.
function Confirm-TestUpdate([Diagnostics.Process]$Client) {
    $idFilter=[System.Windows.Automation.PropertyCondition]::new(
        [System.Windows.Automation.AutomationElement]::ProcessIdProperty,[int]$Client.Id)
    $scope=[System.Windows.Automation.TreeScope]
    $root=[System.Windows.Automation.AutomationElement]::RootElement
    $all=[System.Windows.Automation.Condition]::TrueCondition
    $clock=[Diagnostics.Stopwatch]::StartNew()
    $last=@()
    while ($clock.Elapsed.TotalSeconds -lt 55) {
        if ($Client.HasExited) { throw 'Original client exited before consent' }
        foreach ($win in $root.FindAll($scope::Children,$idFilter)) {
            $nodes=$win.FindAll($scope::Descendants,$all)
            $names=@($nodes | ForEach-Object { $_.Current.Name })
            if ($names.Count) { $last=$names }
            if ($names -notcontains "New version v$target available" -or $names -notcontains 'Later') { continue }
            foreach ($node in $nodes) {
                if ($node.Current.ProcessId -eq $Client.Id -and $node.Current.Name -eq 'Update and restart' -and $node.Current.IsEnabled) {
                    Write-LabLog prompt "Confirmed target v$target in original v$from PID $($Client.Id)"
                    $node.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
                    return
                }
            }
        }
        Start-Sleep -Milliseconds 350
    }
    throw "Expected prompt not found. Last accessible labels: $($last -join ' | ')"
}

# The original application needs a visible window for its accessibility provider.
$client=Start-Process -FilePath $exe -WorkingDirectory $dir -ArgumentList '--open-page','7' -PassThru -RedirectStandardError "$lab/client.log"
try {
    Confirm-TestUpdate $client
    if (!$client.WaitForExit(200000) -or $client.ExitCode -ne 0) { throw 'Old client did not hand off' }
    for ($i=0; $i -lt 450; $i++) {
        $stage=Get-ChildItem -LiteralPath $dir -Directory -Filter '.cc-update-*' -Force | Select-Object -First 1
        if ($stage -and (Test-Path "$($stage.FullName)/error")) { throw (Get-Content "$($stage.FullName)/error") }
        if ($stage -and (Test-Path "$($stage.FullName)/success")) { break }
        Start-Sleep -Milliseconds 200
    }
    if ($i -eq 450) { throw 'Missing success marker' }
    $new=Get-Process -Name CloudClean | Where-Object { $_.Path -eq $exe -and $_.Id -ne $client.Id }
    if (!$new -or (Get-Item $exe).VersionInfo.FileVersion -ne "$target.0") { throw 'Restart version mismatch' }
    for ($i=0; $i -lt 75 -and (Test-Path $stage.FullName); $i++) { Start-Sleep -Milliseconds 200 }
    $new.Refresh()
    if ($new.HasExited -or !$new.Responding -or (Test-Path $stage.FullName)) { throw 'Health or cleanup failure' }
    if ((Get-FileHash $ini).Hash -ne $before -or (Get-Content $fixture) -ne 'preserve this file') { throw 'Profile or user data changed' }
    Write-LabLog restart "PASS responsive PID $($new.Id) version=$target cleanup=ok settings=preserved user-file=preserved"
    # Fetch an independent reference only after the original app has completed its own update.
    $name="CloudClean-$target-win64.zip"
    $asset=$latest.assets | Where-Object name -eq $name
    if ($asset.digest -notmatch '^sha256:([a-fA-F0-9]{64})$') { throw 'Missing target checksum' }
    Get-LabDownload reference "$site/v$target/$name" "$lab/reference.zip" $Matches[1]
    Expand-Archive -LiteralPath "$lab/reference.zip" -DestinationPath "$lab/reference"
    $expected=(Resolve-Path "$lab/reference/CloudClean").Path
    $files=Get-ChildItem $expected -File -Recurse
    foreach ($file in $files) {
        $rel=$file.FullName.Substring($expected.Length+1)
        if ((Get-FileHash $file.FullName).Hash -ne (Get-FileHash -LiteralPath (Join-Path $dir $rel)).Hash) { throw "Hash mismatch: $rel" }
    }
    Write-LabLog payload "PASS $($files.Count) files match the official $target archive"
    "Verified published v$from to v$target including consent, restart, cleanup and $($files.Count) file hashes." >> $env:GITHUB_STEP_SUMMARY
    [void]$new.CloseMainWindow()
} finally {
    if (Test-Path "$lab/client.log") {
        Get-Content "$lab/client.log" -Tail 15 | ForEach-Object { Write-LabLog client $_ }
    }
}
