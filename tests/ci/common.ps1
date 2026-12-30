# SPDX-License-Identifier: GPL-3.0-only
# Shared by Windows runners. Never log tokens, signed query strings or environment dumps.
$ErrorActionPreference = 'Stop'
$script:logRoot = Join-Path (Resolve-Path "$PSScriptRoot/../..") 'build/ci'
New-Item -ItemType Directory -Force $script:logRoot | Out-Null
function Write-LabLog([string]$Step,[string]$Message) {
    $safe = $Message -replace '(?i)(https?://[^\s?]+)\?[^\s]+','$1?[redacted]' -replace '(?i)Bearer\s+\S+','Bearer [redacted]'
    $line = "[{0:O}] [{1}] {2}" -f [DateTime]::UtcNow,$Step,$safe
    Add-Content -LiteralPath "$script:logRoot/events.log" -Value $line -Encoding utf8
    Write-Host $line
}

function Invoke-LabCommand {
    param([string]$Step,[string]$Program,[string[]]$Arguments,[switch]$Network)
    $transient = 'timed? ?out|temporary failure|connection (reset|aborted)|remote end closed|name resolution|failed to establish a new connection|HTTP.{0,20}\b(408|429|500|502|503|504)\b'
    for ($attempt=1; $attempt -le 3; $attempt++) {
        Write-LabLog $Step "attempt=$attempt executable=$Program"
        $timer=[Diagnostics.Stopwatch]::StartNew()
        $path="$script:logRoot/$Step-$attempt.log"
        $networkError=$false
        & $Program @Arguments 2>&1 | ForEach-Object {
            $line = "$_" -replace '(?i)(https?://[^\s?]+)\?[^\s]+','$1?[redacted]' -replace '(?i)Bearer\s+\S+','Bearer [redacted]'
            if ($line -match $transient) { $networkError=$true }
            $line
        } | Tee-Object -FilePath $path | Out-Host
        $code=$LASTEXITCODE
        Write-LabLog $Step "attempt=$attempt exit=$code duration_ms=$($timer.ElapsedMilliseconds)"
        if (!$code) { return }
        if (!$Network -or !$networkError -or $attempt -eq 3) {
            throw "$Step failed (exit $code). See $Step-$attempt.log"
        }
        Write-LabLog $Step "transient download failure, retry in $($attempt*3)s"
        Start-Sleep -Seconds ($attempt*3)
    }
}

function Get-LabDownload([string]$Step,[string]$Url,[string]$Path,[string]$Digest) {
    for ($attempt=1; $attempt -le 3; $attempt++) {
        try {
            Invoke-WebRequest $Url -OutFile $Path -TimeoutSec 120 -ErrorAction Stop
            break
        } catch {
            $status=[int]$_.Exception.Response.StatusCode
            $retry=$status -in 408,429,500,502,503,504 -or (!$status -and $_.Exception -is [System.Net.Http.HttpRequestException]) -or $_.Exception -is [OperationCanceledException]
            if ($_.Exception.ToString() -match 'certificate|SSL|TLS') { $retry=$false }
            $delay=$attempt*3
            if ($_.Exception.Response.Headers.RetryAfter.Delta) {
                $delay=[Math]::Max([double]$delay,$_.Exception.Response.Headers.RetryAfter.Delta.TotalSeconds)
            }
            Write-LabLog $Step "attempt=$attempt status=$status exception=$($_.Exception.GetType().Name) delay_s=$delay"
            if (!$retry -or $attempt -eq 3 -or $delay -gt 30) {throw "$Step download failed (HTTP $status)"}
            Start-Sleep -Seconds $delay
        }
    }
    $actual=(Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
    if ($actual -ne $Digest) { throw "$Step SHA-256 mismatch: expected $Digest, received $actual" }
    Write-LabLog $Step "verified bytes=$((Get-Item -LiteralPath $Path).Length) sha256=$actual"
}

function Build-LabProject([string]$Step,[string]$Project) {
    Push-Location (Split-Path $Project)
    try {
        Invoke-LabCommand "$Step-qmake" qmake @((Split-Path -Leaf $Project),'CONFIG+=release')
        Invoke-LabCommand "$Step-make" mingw32-make @('-j4','release')
    } finally { Pop-Location }
}
