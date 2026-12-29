# Build the small independent updater against the Windows .NET Framework.
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot
$compiler = "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if (!(Test-Path -LiteralPath $compiler)) { throw 'Windows .NET Framework compiler not found' }
New-Item -ItemType Directory -Path "$root/bin" -Force | Out-Null
& $compiler /nologo /target:winexe /platform:x64 /optimize+ /codepage:65001 /r:System.IO.Compression.dll /r:System.Windows.Forms.dll "/win32icon:$root\assets\cloudclean.ico" "/out:$root\bin\CloudClean.Update.exe" "$root\updater\Program.cs"
if ($LASTEXITCODE) { throw 'Updater build failed' }
