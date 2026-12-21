#Requires -Version 5.1
# Create the portable ZIP from a package directory made by package-release.ps1
# and check what was written. Every entry sits below one top folder named
# after the package directory, for example KetupaView-Windows-x64-Portable/.
#
# Windows PowerShell 5.1's Compress-Archive (like .NET Framework's
# ZipFile.CreateFromDirectory) stores "\" in entry names. The ZIP format
# requires "/": with "\", 7-Zip/PeaZip on Linux extract flat files named
# "KetupaView-Windows-x64-Portable\...", and extracting onto an SMB share
# fails for every file. This script writes each entry name with "/".
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)] [string] $PackageDirectory,
    [Parameter(Mandatory = $true)] [string] $ZipFile
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

$root = (Resolve-Path -LiteralPath $PackageDirectory).Path.TrimEnd('\')
$ZipFile = [IO.Path]::GetFullPath($ZipFile)
if (Test-Path -LiteralPath $ZipFile) { throw "Refusing to overwrite $ZipFile" }
if (!(Test-Path -LiteralPath (Join-Path $root 'ketupaview.exe') -PathType Leaf)) {
    throw "Not a KetupaView package directory (no ketupaview.exe): $root"
}
$prefix = Split-Path -Leaf $root
$files = @(Get-ChildItem -LiteralPath $root -Recurse -File -Force | Sort-Object FullName)

$stream = [IO.File]::Open($ZipFile, [IO.FileMode]::CreateNew)
try {
    $archive = New-Object System.IO.Compression.ZipArchive($stream, [System.IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($file in $files) {
            $relative = $file.FullName.Substring($root.Length + 1).Replace('\', '/')
            $entry = $archive.CreateEntry("$prefix/$relative", [System.IO.Compression.CompressionLevel]::Optimal)
            $entry.LastWriteTime = $file.LastWriteTime
            $source = [IO.File]::OpenRead($file.FullName)
            try {
                $target = $entry.Open()
                try { $source.CopyTo($target) } finally { $target.Dispose() }
            } finally {
                $source.Dispose()
            }
        }
    } finally {
        $archive.Dispose()
    }
} finally {
    $stream.Dispose()
}

$zip = [System.IO.Compression.ZipFile]::OpenRead($ZipFile)
try {
    # Check the names exactly as stored; never normalise "\" before checking.
    $entries = @($zip.Entries | ForEach-Object { $_.FullName })
    $badNames = @($entries | Where-Object { $_.Contains('\') -or !$_.StartsWith("$prefix/") })
    if ($badNames.Count -ne 0) {
        throw "Portable ZIP has entry names with '\' or outside the package folder: $($badNames[0])"
    }
    if ($entries.Count -ne $files.Count) {
        throw "Portable ZIP has $($entries.Count) entries for $($files.Count) package files."
    }
    foreach ($required in @('ketupaview.exe', 'platforms/qwindows.dll')) {
        if ($entries -notcontains "$prefix/$required") {
            throw "Portable ZIP is missing $required."
        }
    }
} finally {
    $zip.Dispose()
}
Write-Host "Portable ZIP: $ZipFile ($($files.Count) files)"
