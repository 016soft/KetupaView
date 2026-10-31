#Requires -Version 5.1
<#
Trim the freshly staged Windows portable directory to its PE import closure.
Qt dynamically loads its image, icon, style and QPA plugins; keep every one of
those plugins as an independent root. Do not prune an installed application.
#>
[CmdletBinding()]
param([Parameter(Mandatory = $true)] [string] $PackageDirectory)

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

$queue = New-Object 'System.Collections.Generic.Queue[string]'
$queue.Enqueue($exe)
foreach ($folder in @('platforms', 'imageformats', 'iconengines', 'styles')) {
    $pluginPath = Join-Path $PackageDirectory $folder
    if (Test-Path -LiteralPath $pluginPath) {
        foreach ($plugin in @(Get-ChildItem -LiteralPath $pluginPath -Recurse -File -Filter '*.dll')) {
            $queue.Enqueue($plugin.FullName)
        }
    }
}
$visited = @{}
$needed = @{}
while ($queue.Count -gt 0) {
    $path = $queue.Dequeue()
    if ($visited.ContainsKey($path)) { continue }
    $visited[$path] = $true
    $output = (& $dumpbin /DEPENDENTS $path 2>&1 | Out-String)
    if ($LASTEXITCODE -ne 0) { throw "dumpbin failed for $path : $output" }
    $imports = [regex]::Matches($output, '(?im)^\s*([A-Za-z0-9_.+-]+\.dll)\s*$')
    if ($imports.Count -eq 0) { throw "Cannot read PE imports of $path; refusing to prune." }
    foreach ($m in $imports) {
        $name = $m.Groups[1].Value.ToLowerInvariant()
        if ($rootDlls.ContainsKey($name) -and !$needed.ContainsKey($name)) {
            $needed[$name] = $true
            $queue.Enqueue($rootDlls[$name])
        }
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
@(
    'KetupaView Windows x64 DLL dependency closure',
    'Roots: ketupaview.exe, imageformats, platforms, iconengines, styles',
    'All image decoder plugins are retained as dynamic Qt plugin roots.',
    '',
    'Staged runtime DLLs:'
) + $kept | Set-Content -LiteralPath (Join-Path $PackageDirectory 'RUNTIME-DLLS.txt') -Encoding UTF8
Write-Host "Scanned $($visited.Count) PE files; retained $($kept.Count) root DLLs."
Write-Host "Pruned unused root DLLs: $($removed -join ', ')"
