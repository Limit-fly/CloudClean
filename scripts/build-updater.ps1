# Build the small independent updater against the Windows .NET Framework.
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot
$compiler = "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if (!(Test-Path -LiteralPath $compiler)) { throw 'Windows .NET Framework compiler not found' }
New-Item -ItemType Directory -Path "$root/bin" -Force | Out-Null
# The helper can be compiled before the desktop app. Use the same version source as qmake.
$project = Get-Content -LiteralPath "$root/app/app.pro" -Raw
if ($project -notmatch '(?m)^VERSION\s*=\s*(\d+\.\d+\.\d+)\s*$') { throw 'Missing app version' }
$version = "$($Matches[1]).0"
$metadata = Join-Path (New-Item -ItemType Directory -Force "$root/build") 'UpdaterVersion.cs'
@"
[assembly: System.Reflection.AssemblyProduct("CloudClean")]
[assembly: System.Reflection.AssemblyTitle("CloudClean Update")]
[assembly: System.Reflection.AssemblyVersion("$version")]
[assembly: System.Reflection.AssemblyFileVersion("$version")]
"@ | Set-Content -LiteralPath $metadata -Encoding ascii
& $compiler /nologo /target:winexe /platform:x64 /optimize+ /codepage:65001 /r:System.IO.Compression.dll /r:System.Windows.Forms.dll "/win32icon:$root\assets\cloudclean.ico" "/out:$root\bin\CloudClean.Update.exe" "$root\updater\Program.cs" $metadata
if ($LASTEXITCODE) { throw 'Updater build failed' }
