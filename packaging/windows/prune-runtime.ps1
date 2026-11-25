#Requires -Version 5.1
<#
Trim the freshly staged Windows portable directory to its PE import closure.
Qt dynamically loads its image, icon, style and QPA plugins; keep every one of
those plugins as an independent root. Do not prune an installed application.

-DynamicRootDlls names root-level DLLs that the application opens itself at
run time with LoadLibrary. No PE import table mentions them, so without this
they would be pruned. Each one is kept, its staged imports are kept
recursively, and every import it needs must be either staged, a Windows system
DLL, or listed in -AllowedExternalDlls (driver-provided DLLs that are never
shipped). -ForbiddenDlls names DLLs that a dynamic root must not need at all
and that must never be staged in the package. KetupaView currently passes
none of them: Qt Multimedia's FFmpeg DLLs are imports of its plugin.

-ReportFile receives the dependency report (RUNTIME-DLLS.txt). It is a
packaging diagnostic, so it must be outside the package directory.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)] [string] $PackageDirectory,
    [Parameter(Mandatory = $true)] [string] $ReportFile,
    [string[]] $DynamicRootDlls = @(),
    [string[]] $AllowedExternalDlls = @(),
    [string[]] $ForbiddenDlls = @()
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$PackageDirectory = (Resolve-Path -LiteralPath $PackageDirectory).Path
$exe = Join-Path $PackageDirectory 'ketupaview.exe'
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) {
    throw "Refusing a directory without ketupaview.exe: $PackageDirectory"
}
$dumpbin = (Get-Command dumpbin.exe -ErrorAction Stop).Source
$rootDlls = @{}
foreach ($dll in @(Get-ChildItem -LiteralPath $PackageDirectory -File -Filter '*.dll')) {
    $key = $dll.Name.ToLowerInvariant()
    if ($rootDlls.ContainsKey($key)) { throw "Duplicate DLL: $key" }
    $rootDlls[$key] = $dll.FullName
}
if ($rootDlls.Count -lt 10) { throw 'Staged runtime is unexpectedly small; refusing to prune.' }
$ReportFile = [System.IO.Path]::GetFullPath($ReportFile)
if ($ReportFile.StartsWith($PackageDirectory.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase)) {
    throw "The runtime report must not be written into the package: $ReportFile"
}
if (Test-Path -LiteralPath $ReportFile) { throw "Refusing to overwrite existing runtime report: $ReportFile" }
$forbidden = @($ForbiddenDlls | ForEach-Object { $_.ToLowerInvariant() })
foreach ($name in $forbidden) {
    if ($rootDlls.ContainsKey($name)) { throw "$name must not be shipped in the package." }
}

$importCache = @{}
function Get-PeImports([string] $Path) {
    if ($importCache.ContainsKey($Path)) { return $importCache[$Path] }
    $output = (& $dumpbin /DEPENDENTS $Path 2>&1 | Out-String)
    if ($LASTEXITCODE -ne 0) { throw "dumpbin failed for $Path : $output" }
    $imports = @([regex]::Matches($output, '(?im)^\s*([A-Za-z0-9_.+-]+\.dll)\s*$') |
                 ForEach-Object { $_.Groups[1].Value.ToLowerInvariant() })
    if ($imports.Count -eq 0) { throw "Cannot read PE imports of $Path; refusing to prune." }
    $importCache[$Path] = $imports
    return $imports
}

$queue = New-Object 'System.Collections.Generic.Queue[string]'
$queue.Enqueue($exe)
foreach ($folder in @('platforms', 'imageformats', 'iconengines', 'multimedia', 'styles', 'tls')) {
    $pluginPath = Join-Path $PackageDirectory $folder
    if (Test-Path -LiteralPath $pluginPath) {
        foreach ($plugin in @(Get-ChildItem -LiteralPath $pluginPath -Recurse -File -Filter '*.dll')) {
            $queue.Enqueue($plugin.FullName)
        }
    }
}
$needed = @{}
$dynamicRoots = @($DynamicRootDlls | ForEach-Object { $_.ToLowerInvariant() } | Select-Object -Unique)
foreach ($name in $dynamicRoots) {
    if (!$rootDlls.ContainsKey($name)) {
        throw "Dynamic root DLL is not staged in the package: $name"
    }
    # A dynamic root is retained itself, not only the DLLs it imports.
    $needed[$name] = $true
    $queue.Enqueue($rootDlls[$name])
}
$visited = @{}
while ($queue.Count -gt 0) {
    $path = $queue.Dequeue()
    if ($visited.ContainsKey($path)) { continue }
    $visited[$path] = $true
    foreach ($name in @(Get-PeImports $path)) {
        if ($rootDlls.ContainsKey($name) -and !$needed.ContainsKey($name)) {
            $needed[$name] = $true
            $queue.Enqueue($rootDlls[$name])
        }
    }
}

# For each dynamic root: its staged closure, and every import outside the
# package, which must be a Windows system DLL or an allowed driver DLL.
$systemDirectory = [Environment]::SystemDirectory
$allowedExternal = @($AllowedExternalDlls | ForEach-Object { $_.ToLowerInvariant() })
$dynamicReport = @()
foreach ($root in $dynamicRoots) {
    $closure = @{}
    $external = @{}
    $pending = New-Object 'System.Collections.Generic.Queue[string]'
    $pending.Enqueue($root)
    $seen = @{ $root = $true }
    while ($pending.Count -gt 0) {
        $current = $pending.Dequeue()
        foreach ($name in @(Get-PeImports $rootDlls[$current])) {
            if ($seen.ContainsKey($name)) { continue }
            $seen[$name] = $true
            if ($forbidden -contains $name) {
                throw "$root needs $name (through $current), which a release runtime must not require."
            }
            if ($rootDlls.ContainsKey($name)) {
                $closure[$name] = $true
                $pending.Enqueue($name)
            } elseif ($name -match '^(api|ext)-ms-' -or
                      (Test-Path -LiteralPath (Join-Path $systemDirectory $name)) -or
                      $allowedExternal -contains $name) {
                $external[$name] = $true
            } else {
                throw "$root needs $name (through $current), which is neither in the package, " +
                      'a Windows system DLL, nor an allowed driver DLL; refusing an incomplete runtime.'
            }
        }
    }
    $dynamicReport += [pscustomobject]@{
        Root = $root
        Staged = @($closure.Keys | Sort-Object)
        External = @($external.Keys | Sort-Object)
    }
}

$removed = @()
foreach ($name in @($rootDlls.Keys | Sort-Object)) {
    if (!$needed.ContainsKey($name)) {
        Remove-Item -LiteralPath $rootDlls[$name] -Force
        $removed += $name
    }
}
$kept = @(Get-ChildItem -LiteralPath $PackageDirectory -File -Filter '*.dll' |
          Sort-Object Name | Select-Object -ExpandProperty Name)
$roots = @('ketupaview.exe', 'imageformats', 'platforms', 'iconengines', 'multimedia', 'styles', 'tls') + $dynamicRoots
$lines = @(
    'KetupaView Windows x64 DLL dependency closure',
    "Roots: $($roots -join ', ')",
    'All image decoder plugins are retained as dynamic Qt plugin roots.'
)
if ($dynamicReport.Count -gt 0) {
    $lines += ''
    $lines += 'DLLs opened at run time with LoadLibrary (kept with their imports):'
    foreach ($entry in $dynamicReport) {
        $lines += "  $($entry.Root)"
        $lines += "    staged imports kept: $(if ($entry.Staged) { $entry.Staged -join ', ' } else { '(none)' })"
        $lines += "    expected from Windows or the graphics driver: $($entry.External -join ', ')"
    }
}
$lines += ''
$lines += 'Staged runtime DLLs:'
$lines + $kept | Set-Content -LiteralPath $ReportFile -Encoding UTF8
Write-Host "Scanned $($visited.Count) PE files; retained $($kept.Count) root DLLs."
Write-Host "Pruned unused root DLLs: $($removed -join ', ')"
