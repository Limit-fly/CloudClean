# SPDX-License-Identifier: GPL-3.0-only
# Check the exact main revision before submitting and again after human approval.
param([Parameter(Mandatory)][ValidateSet('Check','Publish')][string]$Mode)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$repo='Limit-fly/CloudClean'
if ($env:GITHUB_REPOSITORY -cne $repo -or $env:GITHUB_REF -ne 'refs/heads/main' -or
    $env:GITHUB_EVENT_NAME -ne 'workflow_dispatch') { throw 'Release must run on the upstream main branch' }
if ((Get-Content app/app.pro -Raw) -notmatch '(?m)^VERSION\s*=\s*(\d+\.\d+\.\d+)\s*$') { throw 'Missing version' }
$version=$Matches[1]
if (!(Get-Content src/core/ReleaseClient.h -Raw).Contains("QStringLiteral(""$version"")")) { throw 'Online version mismatch' }
"version=$version" >> $env:GITHUB_OUTPUT
if ($Mode -eq 'Check' -and $env:REHEARSAL -eq 'true') { return }
if ($env:REHEARSAL -ne 'false') { throw 'Explicit production mode required' }
$sha=$env:GITHUB_SHA
if ((gh api "repos/$repo/commits/main" --jq '.sha') -ne $sha) { throw 'main changed' }
$runs=gh api "repos/$repo/actions/workflows/preflight.yml/runs?head_sha=$sha&branch=main&per_page=1" | ConvertFrom-Json
if (!$runs.workflow_runs -or $runs.workflow_runs[0].conclusion -ne 'success') { throw "Wait for preflight success on $sha" }
$latest=gh api "repos/$repo/releases/latest" | ConvertFrom-Json
if ($latest.tag_name -notmatch '^v(\d+\.\d+\.\d+)$') { throw 'Unexpected previous version' }
$from=$Matches[1]
if ([version]$version -le [version]$from) { throw 'Version must increase' }
$previous=$latest.assets | Where-Object name -eq "CloudClean-$from-win64.zip"
if ($previous.digest -notmatch '^sha256:([a-f0-9]{64})$') { throw 'Missing previous portable digest' }
$hash=$Matches[1]
$tag="v$version"
if (gh api "repos/$repo/git/matching-refs/tags/$tag" --jq '.[].ref' | Where-Object { $_ -eq "refs/tags/$tag" }) { throw 'Tag already exists' }
if ($Mode -eq 'Check') {
    "previous=$from" >> $env:GITHUB_OUTPUT
    "digest=$hash" >> $env:GITHUB_OUTPUT
    return
}
if ($from -ne $env:PREVIOUS -or $hash -ne $env:PREVIOUS_DIGEST) { throw 'Previous release changed' }
& "$PSScriptRoot/verify.ps1" -Directory dist -Kind Bundle -Version $version
$files=@(Get-Item "dist/CloudClean-$version-win64.zip","dist/CloudClean-$version-win64-setup.exe")
$notes=@(
    "云净清理 CloudClean $tag · Windows x64",
    '',
    '单文件安装版支持中英文离线安装。便携版请完整解压后运行 CloudClean.exe。',
    'The installer, application and updater carry timestamped Windows signatures.',
    '',
    "[Code signing policy](https://github.com/$repo/blob/$tag/docs/code-signing.md)",
    '',
    '### SHA-256'
)
foreach ($file in $files) { $notes+="- $($file.Name) — $((Get-FileHash $file.FullName).Hash.ToLowerInvariant())" }
$notes | Set-Content release.md -Encoding utf8
# No clobber or automatic retry of writes. A failed upload must stay in draft.
gh release create $tag $files.FullName --draft --target $sha --title "CloudClean $tag · 云净清理" --notes-file release.md
$draft=(gh api "repos/$repo/releases?per_page=100" | ConvertFrom-Json) | Where-Object tag_name -eq $tag
if (!$draft.draft -or $draft.target_commitish -ne $sha -or $draft.assets.Count -ne 2) { throw 'Unexpected draft' }
foreach ($file in $files) {
    $asset=$draft.assets | Where-Object name -eq $file.Name
    if ($asset.state -ne 'uploaded' -or $asset.size -ne $file.Length -or
        $asset.digest -ne "sha256:$((Get-FileHash $file.FullName).Hash)") { throw "Check uploaded $($file.Name)" }
}
gh release edit $tag --draft=false --latest
