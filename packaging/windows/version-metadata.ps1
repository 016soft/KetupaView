function Read-KetupaViewVersionMetadata {
    param(
        [Parameter(Mandatory = $true)]
        [string] $MetadataFile,
        [Parameter(Mandatory = $true)]
        [string] $Executable
    )

    if (!(Test-Path -LiteralPath $MetadataFile -PathType Leaf)) {
        throw "Version metadata is missing; reconfigure and build KetupaView first: $MetadataFile"
    }
    $metadata = Get-Content -LiteralPath $MetadataFile -Raw | ConvertFrom-Json -ErrorAction Stop
    if ($metadata -isnot [pscustomobject] -or
        ($metadata.schema_version -isnot [int] -and $metadata.schema_version -isnot [long]) -or
        $metadata.schema_version -ne 1 -or
        $metadata.version -isnot [string] -or
        $metadata.version -cnotmatch '^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$') {
        throw "Invalid KetupaView version metadata: $MetadataFile"
    }
    foreach ($component in $metadata.version.Split('.')) {
        if ($component.Length -gt 5 -or [int]$component -gt 65535) {
            throw 'Version components must fit Windows VERSIONINFO (0..65535).'
        }
    }
    if ($metadata.source_commit -isnot [string] -or
        $metadata.source_commit -cnotmatch '^([0-9a-f]{40})?$' -or
        $metadata.source_dirty -isnot [bool]) {
        throw "Invalid source identity in version metadata: $MetadataFile"
    }
    $fileVersion = [System.Diagnostics.FileVersionInfo]::GetVersionInfo($Executable)
    if ($fileVersion.ProductVersion -cne $metadata.version) {
        throw "Executable ProductVersion '$($fileVersion.ProductVersion)' does not match package version '$($metadata.version)'."
    }
    # Dirty checkouts and source archives remain useful local test builds.
    # The CI publisher separately requires an exact clean source commit.
    return $metadata
}
