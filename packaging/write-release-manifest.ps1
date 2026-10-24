# Copyright (C) 2026 [COPYRIGHT HOLDER TO CONFIRM]
# SPDX-License-Identifier: GPL-3.0-only
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string] $ReleaseId,
    [Parameter(Mandatory = $true)]
    [ValidateSet('windows-x64', 'linux-x86_64')]
    [string] $Platform,
    [Parameter(Mandatory = $true)]
    [string] $BinaryArtifact,
    [Parameter(Mandatory = $true)]
    [string] $SourceArchive,
    [Parameter(Mandatory = $true)]
    [string] $SourceManifest,
    [Parameter(Mandatory = $true)]
    [string] $BuildInfoFile,
    [Parameter(Mandatory = $true)]
    [string] $Commit,
    [Parameter(Mandatory = $true)]
    [string] $OutputFile
)

$ErrorActionPreference = 'Stop'
$binary = (Resolve-Path $BinaryArtifact).Path
$source = (Resolve-Path $SourceArchive).Path
$sourceRecord = Get-Content -LiteralPath (Resolve-Path $SourceManifest) -Raw | ConvertFrom-Json
$buildInfo = Get-Content -LiteralPath (Resolve-Path $BuildInfoFile) -Raw
if ($sourceRecord.projectCommit -ne $Commit -or $sourceRecord.releaseId -ne $ReleaseId -or $sourceRecord.reviewStatus -ne 'APPROVED') {
    throw 'Binary and corresponding-source commit must match and the source manifest must have an approved compliance review.'
}
if ($buildInfo -notmatch [regex]::Escape("Git commit: $Commit")) {
    throw 'Build information does not identify the corresponding-source commit.'
}
$sourceHash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash.ToLowerInvariant()
if ($sourceRecord.sourceArchiveSha256 -ne $sourceHash) {
    throw 'Corresponding-source archive SHA-256 does not match its source manifest.'
}
$artifactHash = (Get-FileHash -LiteralPath $binary -Algorithm SHA256).Hash.ToLowerInvariant()
$manifest = [ordered]@{
    schemaVersion = 1
    project = 'KetupaView'
    releaseId = $ReleaseId
    platform = $Platform
    projectCommit = $Commit
    binary = [ordered]@{ file = [System.IO.Path]::GetFileName($binary); sha256 = $artifactHash }
    correspondingSource = [ordered]@{ file = [System.IO.Path]::GetFileName($source); sha256 = $sourceHash; sourceManifest = [System.IO.Path]::GetFileName((Resolve-Path $SourceManifest).Path) }
    buildInfo = $buildInfo
}
$outputPath = [System.IO.Path]::GetFullPath($OutputFile)
if (Test-Path $outputPath) { throw "Refusing to overwrite release manifest: $outputPath" }
$manifest | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $outputPath -Encoding utf8
Write-Host "Created release manifest: $OutputFile"
