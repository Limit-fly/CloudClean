# SPDX-License-Identifier: GPL-3.0-only
# Only the explicit rehearsal may inspect unsigned files. By default fail closed.
param(
    [Parameter(Mandatory)][ValidatePattern('^\d+\.\d+\.\d+$')][string]$Version,
    [Parameter(Mandatory)][string]$Directory,
    [ValidateSet('Programs','Installer','Bundle')][string]$Kind='Programs',
    [switch]$Rehearsal
)
$ErrorActionPreference='Stop'
function Confirm-Binary([string]$Path) {
    $file=Get-Item -LiteralPath $Path
    $info=$file.VersionInfo
    # Inno Setup pads the version strings with spaces.
    if ($info.ProductName.Trim() -cne 'CloudClean' -or $info.ProductVersion.Trim() -ne "$Version.0" -or
        $info.FileVersion.Trim() -ne "$Version.0") { throw "Wrong product/version in $Path" }
    $sig=Get-AuthenticodeSignature -LiteralPath $file.FullName
    if (!$Rehearsal) {
        if ($sig.Status -ne 'Valid' -or $sig.SignatureType -ne 'Authenticode' -or !$sig.TimeStamperCertificate) {
            throw "Missing valid timestamped Authenticode signature on $Path ($($sig.Status))"
        }
        $publisher=$sig.SignerCertificate.GetNameInfo('SimpleName',$false)
        if ($publisher -cne 'SignPath Foundation') { throw "Unexpected publisher on $Path ($publisher)" }
        Write-Host "Publisher=$publisher certificate=$($sig.SignerCertificate.Thumbprint)"
    }
    Write-Host "$($file.Name) version=$Version signature=$($sig.Status) SHA256=$((Get-FileHash $file.FullName).Hash)"
}
$programs=$Directory
if ($Kind -ne 'Programs') { Confirm-Binary "$Directory/CloudClean-$Version-win64-setup.exe" }
if ($Kind -eq 'Bundle') {
    # Re-read the final ZIP, including on the clean publishing runner.
    $stage=Join-Path ([IO.Path]::GetTempPath()) ("cc-verify-"+[guid]::NewGuid().ToString('N'))
    Expand-Archive -LiteralPath "$Directory/CloudClean-$Version-win64.zip" -DestinationPath $stage
    $programs=Join-Path $stage CloudClean
}
if ($Kind -ne 'Installer') {
    foreach ($name in 'CloudClean.exe','CloudClean.Update.exe') {
        Confirm-Binary "$programs/$name"
        if ($Kind -eq 'Bundle' -and (Test-Path "bin/$name") -and
            (Get-FileHash "$programs/$name").Hash -ne (Get-FileHash "bin/$name").Hash) {
            throw "Packaged binary changed after signing: $name"
        }
    }
}
