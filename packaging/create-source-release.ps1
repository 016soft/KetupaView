# Copyright (C) 2026 SzabKel (https://github.com/SzabKel)
# SPDX-License-Identifier: GPL-3.0-only
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string] $Commit,
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^[A-Za-z0-9][A-Za-z0-9._-]*$')]
    [string] $ReleaseId,
    [Parameter(Mandatory = $true)]
    [string] $ThirdPartySourceDirectory,
    [Parameter(Mandatory = $true)]
    [string] $OutputDirectory,
    [string] $ComplianceReviewFile
)

$ErrorActionPreference = 'Stop'
$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$thirdPartySourceDirectory = (Resolve-Path $ThirdPartySourceDirectory).Path
$outputDirectory = [System.IO.Path]::GetFullPath($OutputDirectory)

$resolvedCommit = (& git -C $projectRoot rev-parse --verify "$Commit^{commit}").Trim()
if ($LASTEXITCODE -ne 0) {
    throw "Revision is not a Git commit: $Commit"
}
$head = (& git -C $projectRoot rev-parse HEAD).Trim()
if ($resolvedCommit -ne $head) {
    throw "Source export must be made from the checked-out commit ($head), not $resolvedCommit."
}
$status = @(& git -C $projectRoot status --porcelain --untracked-files=all)
if ($status.Count -ne 0) {
    throw 'Source export requires a clean worktree. Commit intended source changes first; ignored build trees are not included.'
}

$projectPrefix = $projectRoot.TrimEnd('\') + '\'
if ($outputDirectory.StartsWith($projectPrefix, [System.StringComparison]::OrdinalIgnoreCase)) {
    throw 'Source-release output must be outside the Git worktree.'
}
$thirdPartyFiles = @(Get-ChildItem -LiteralPath $thirdPartySourceDirectory -File -Recurse | Sort-Object FullName)
if ($thirdPartyFiles.Count -eq 0) {
    throw 'Third-party source input directory is empty; no corresponding-source bundle can be made.'
}

$tar = Get-Command tar.exe -ErrorAction SilentlyContinue
if (!$tar) {
    throw 'Windows tar.exe is required to create the source archive.'
}
New-Item -ItemType Directory -Path $outputDirectory -Force | Out-Null
$archivePath = Join-Path $outputDirectory "KetupaView-$ReleaseId-Source.tar.gz"
$manifestPath = Join-Path $outputDirectory "KetupaView-$ReleaseId-Source-manifest.json"
if ((Test-Path $archivePath) -or (Test-Path $manifestPath)) {
    throw "Refusing to overwrite an existing source release for $ReleaseId."
}

$reviewStatus = 'BLOCKED'
if ($ComplianceReviewFile) {
    $reviewPath = (Resolve-Path $ComplianceReviewFile).Path
    $reviewText = Get-Content -LiteralPath $reviewPath -Raw
    if ($reviewText -notmatch '(?m)^REVIEW-STATUS:\s*APPROVED\s*$') {
        throw 'Compliance review file must contain an explicit REVIEW-STATUS: APPROVED line.'
    }
    $reviewStatus = 'APPROVED'
}

$tempBase = Join-Path $env:LOCALAPPDATA 'Temp\opencode'
New-Item -ItemType Directory -Path $tempBase -Force | Out-Null
$stage = Join-Path $tempBase "ketupaview-source-$([guid]::NewGuid().ToString('N'))"
New-Item -ItemType Directory -Path $stage | Out-Null
try {
    $sourceRoot = Join-Path $stage "KetupaView-$ReleaseId"
    New-Item -ItemType Directory -Path $sourceRoot | Out-Null
    $projectTar = Join-Path $stage 'project.tar'
    & git -C $projectRoot archive --format=tar --output=$projectTar $resolvedCommit
    if ($LASTEXITCODE -ne 0) {
        throw 'git archive failed.'
    }
    & $tar.Source -xf $projectTar -C $sourceRoot
    if ($LASTEXITCODE -ne 0) {
        throw 'Could not extract the committed project source into the source-release staging directory.'
    }

    $sourceInput = Join-Path $sourceRoot 'third-party-source'
    Copy-Item -LiteralPath $thirdPartySourceDirectory -Destination $sourceInput -Recurse
    $sourceRows = foreach ($file in $thirdPartyFiles) {
        $relative = $file.FullName.Substring($thirdPartySourceDirectory.Length).TrimStart('\', '/') -replace '\\', '/'
        [ordered]@{
            path = "third-party-source/$relative"
            bytes = $file.Length
            sha256 = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
        }
    }
    $tree = (& git -C $projectRoot rev-parse "$resolvedCommit^{tree}").Trim()
    $sourceRecord = [ordered]@{
        schemaVersion = 1
        project = 'KetupaView'
        releaseId = $ReleaseId
        projectCommit = $resolvedCommit
        projectTree = $tree
        worktreeClean = $true
        sourceDistributionMethod = 'GPLv3 Section 6(d): corresponding source is offered at the same release location, with no additional charge.'
        reviewStatus = $reviewStatus
        reviewNote = if ($reviewStatus -eq 'APPROVED') { 'A human review record approved the exact source/notice inputs; detailed reviewer notes are retained separately and are not embedded in this archive.' } else { 'No compliance review record supplied. Source completeness and redistribution rights remain unverified.' }
        thirdPartySources = @($sourceRows)
        sourceArchiveSha256 = 'See adjacent source-manifest sidecar.'
    }
    $sourceRecord | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $sourceRoot 'SOURCE-MANIFEST.json') -Encoding utf8

    & $tar.Source -czf $archivePath -C $stage "KetupaView-$ReleaseId"
    if ($LASTEXITCODE -ne 0) {
        throw 'tar.exe could not create the corresponding-source archive.'
    }
    $archiveHash = (Get-FileHash -LiteralPath $archivePath -Algorithm SHA256).Hash.ToLowerInvariant()
    $sourceRecord.sourceArchiveSha256 = $archiveHash
    $sourceRecord | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $manifestPath -Encoding utf8
    Write-Host "Created source archive: $archivePath"
    Write-Host "SHA-256: $archiveHash"
    Write-Host "Review status: $reviewStatus"
}
finally {
    if (Test-Path $stage) {
        Remove-Item -LiteralPath $stage -Recurse -Force
    }
}
