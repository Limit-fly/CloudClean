# SPDX-License-Identifier: GPL-3.0-only
# A disposable hosted VM, no trusted root, no exported key and no release artifacts.
param([Parameter(Mandatory)][string[]]$Files)
$ErrorActionPreference='Stop'
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:LAB_ENVIRONMENT -ne 'github-hosted' -or
    $env:REHEARSAL -ne 'true') { throw 'Use the hosted rehearsal only' }
$cert=New-SelfSignedCertificate -Type CodeSigningCert -Subject 'CN=CloudClean CI TEST ONLY' -KeyExportPolicy NonExportable -CertStoreLocation Cert:\CurrentUser\My -NotAfter (Get-Date).AddDays(1)
$tool=Get-ChildItem 'C:\Program Files (x86)\Windows Kits\10\bin\10.*\x64\signtool.exe' |
    Sort-Object FullName -Descending | Select-Object -First 1
foreach ($file in $Files) {
    & $tool.FullName sign /fd SHA256 /sha1 $cert.Thumbprint $file
    if ($LASTEXITCODE) { throw "Test signing failed for $file" }
    $embedded=[Security.Cryptography.X509Certificates.X509Certificate]::CreateFromSignedFile((Resolve-Path $file).Path)
    if ($embedded.GetCertHashString() -ne $cert.Thumbprint) { throw "Missing embedded test certificate on $file" }
    Write-Host "PASS embedded test certificate on $file"
}
