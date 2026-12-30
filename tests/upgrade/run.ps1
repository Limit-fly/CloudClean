# SPDX-License-Identifier: GPL-3.0-only
# Execute the actual shipped helper on independent copies. No production install is touched.
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$version=(Get-Item "$root/bin/CloudClean.exe").VersionInfo.FileVersion -replace '\.0$',''
if ($version -notmatch '^\d+\.\d+\.\d+$' -or !(Get-Content "$root/src/core/ReleaseClient.h" -Raw).Contains("QStringLiteral(""$version"")")) {
    throw "Application and online update version mismatch ($version)"
}
$bundle = "$root/dist/CloudClean-$version-win64.zip"
$compiler = "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
$lab = Join-Path $root ("build\upgrade-" + [guid]::NewGuid().ToString('N'))
# Legacy csc interprets a forward slash as an option delimiter in source paths.
$versionSource=Join-Path $lab 'Version.cs'
New-Item -ItemType Directory -Path $lab | Out-Null
Set-Content -LiteralPath $versionSource -Value "static class LabVersion { public const string Number = ""$version""; }"
& $compiler /nologo /target:winexe /platform:x64 "/out:$lab\previous.exe" $versionSource "$PSScriptRoot\LabHost.cs"
if ($LASTEXITCODE) { throw "Previous host build failed" }
& $compiler /nologo /target:winexe /platform:x64 /define:BROKEN "/out:$lab\broken.exe" $versionSource "$PSScriptRoot\LabHost.cs"
if ($LASTEXITCODE) { throw 'Host build failed' }
Add-Type -AssemblyName System.IO.Compression.FileSystem
foreach ($case in 'hash','traversal','locked','crash','success') {
    "Testing $case with candidate $version"
    $dir = Join-Path $lab "$case test"
    $id = [guid]::NewGuid().ToString('N')
    $stage = Join-Path $dir ".cc-update-$id-a1B2c3"
    New-Item -ItemType Directory -Path $stage -Force | Out-Null
    $exe = "$dir\CloudClean.exe"
    $zip = "$stage\package.zip"
    Copy-Item -LiteralPath "$lab/previous.exe" -Destination $exe
    Copy-Item -LiteralPath "$root/bin/CloudClean.Update.exe" -Destination $stage
    Copy-Item -LiteralPath $bundle -Destination $zip
    Set-Content -LiteralPath "$dir/fixture.txt" -Value 'unrelated data'
    Set-Content -LiteralPath "$dir/Qt6Core.dll" -Value 'previous library'
    Set-Content -LiteralPath "$dir/Qt6Gui.dll" -Value 'previous GUI library'
    $old = (Get-FileHash $exe).Hash
    if ($case -in 'crash','traversal') {
        $archive = [IO.Compression.ZipFile]::Open($zip,'Update')
        try {
            if ($case -eq 'crash') {
                $archive.GetEntry('CloudClean/CloudClean.exe').Delete()
                [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive,"$lab/broken.exe",'CloudClean/CloudClean.exe')
            } else {
                [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive,"$dir/fixture.txt",'CloudClean/../escaped.txt')
            }
        } finally { $archive.Dispose() }
    }
    $hash = (Get-FileHash $zip).Hash.ToLowerInvariant()
    if ($case -eq 'hash') { $hash = '0'*64 }
    $lock = $null
    try {
        if ($case -eq 'locked') { $lock = [IO.File]::OpenRead("$dir/Qt6Gui.dll") }
        $hostProcess = Start-Process $exe -ArgumentList $hash -WindowStyle Hidden -WorkingDirectory $dir -PassThru
        if (!$hostProcess.WaitForExit(60000)) { throw "Timed out in $case" }
        $helper = Get-Process -Id ([int](Get-Content "$dir/helper.pid")) -ErrorAction SilentlyContinue
        if ($helper -and !$helper.WaitForExit(70000)) { throw "Helper timed out in $case" }
    } finally { if ($lock) { $lock.Dispose() } }
    if (Test-Path -LiteralPath "$stage/error") {
        "Updater result in $case = $(Get-Content -LiteralPath "$stage/error" -Raw)"
    }
    if ((Get-Content "$dir/fixture.txt") -ne 'unrelated data') { throw 'Unrelated file changed' }
    if ($case -eq 'success') {
        $app = Get-Process -Name CloudClean -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe }
        if (!$app -or !(Test-Path -LiteralPath "$stage/success") -or (Get-FileHash $exe).Hash -ne (Get-FileHash "$root/bin/CloudClean.exe").Hash) { throw 'New app launch failed' }
        if (!$app.Responding) { throw 'App not responsive' }
        [void]$app.CloseMainWindow()
        if (!$app.WaitForExit(10000)) { throw 'Test instance still running' }
    } else {
        if ((Get-FileHash $exe).Hash -ne $old -or (Get-Content "$dir/Qt6Core.dll") -ne 'previous library' -or
            (Get-Content "$dir/Qt6Gui.dll") -ne 'previous GUI library' -or (Test-Path "$dir/escaped.txt") -or
            !(Test-Path "$stage/error") -or (Test-Path "$dir/libgcc_s_seh-1.dll")) { throw "Unsafe failure in $case" }
        if ($case -in 'locked','crash') {
            for ($i=0;$i -lt 50 -and !(Test-Path "$dir/restored");$i++) { Start-Sleep -Milliseconds 100 }
            if ((Get-Content "$dir/restored") -ne $id) { throw "Rollback failed in $case" }
        } elseif (Test-Path "$stage/go") { throw "Invalid package accepted in $case" }
    }
    "PASS $case"
}
