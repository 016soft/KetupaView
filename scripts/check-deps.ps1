param(
    [switch] $Json
)

$ErrorActionPreference = 'Continue'
$checks = [System.Collections.Generic.List[object]]::new()
$hasFailures = $false

function Add-Check {
    param([string] $Name, [ValidateSet('PASS', 'WARN', 'FAIL')] [string] $Status,
          [string] $Detail)

    $script:checks.Add([pscustomobject]@{
        name = $Name
        status = $Status
        detail = $Detail
    })
    if ($Status -eq 'FAIL') {
        $script:hasFailures = $true
    }
}

function Get-CommandPath([string] $Name) {
    $command = Get-Command $Name -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($command) { return $command.Source }
    return $null
}

function Get-QtVersion([string] $QMake) {
    if (!$QMake) { return $null }
    $versionOutput = & $QMake --version 2>&1 | Out-String
    if ($versionOutput -match 'Using Qt version\s+([0-9]+\.[0-9]+\.[0-9]+)') {
        return $Matches[1]
    }
    return $null
}

$cmake = Get-CommandPath 'cmake.exe'
if (!$cmake) {
    Add-Check 'CMake' 'FAIL' 'CMake 3.30+ is required. Install CMake and add it to PATH.'
} else {
    $cmakeOutput = & $cmake --version 2>&1 | Out-String
    if ($cmakeOutput -match 'cmake version\s+([0-9]+\.[0-9]+\.[0-9]+)') {
        $cmakeVersion = [version]$Matches[1]
        if ($cmakeVersion -ge [version]'3.30.0') {
            Add-Check 'CMake' 'PASS' "$cmakeVersion ($cmake)"
        } else {
            Add-Check 'CMake' 'FAIL' "Found $cmakeVersion; install CMake 3.30 or newer."
        }
    } else {
        Add-Check 'CMake' 'FAIL' "Could not parse version from $cmake."
    }
}

$git = Get-CommandPath 'git.exe'
if ($git) { Add-Check 'Git' 'PASS' $git }
else { Add-Check 'Git' 'FAIL' 'Git is required for the pinned KDE source checkouts. Install Git and add it to PATH.' }
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path

$manifestPath = Join-Path $repoRoot 'vcpkg.json'
try {
    $manifest = Get-Content $manifestPath -Raw | ConvertFrom-Json
    $baseline = $manifest.'builtin-baseline'
    $manifestDependencies = @($manifest.dependencies | ForEach-Object {
        if ($_ -is [string]) { $_ } else { $_.name }
    })
    $requiredManifestPackages = @('libarchive', 'libzip', 'libwebp', 'libraw', 'openjpeg', 'libheif', 'pkgconf')
    $missingManifestPackages = @($requiredManifestPackages | Where-Object {
        $_ -notin $manifestDependencies
    })
    if ($baseline -match '^[0-9a-fA-F]{40}$' -and $missingManifestPackages.Count -eq 0) {
        Add-Check 'vcpkg manifest' 'PASS' "Pinned baseline $baseline includes HEIC decoder and pkgconf host dependencies."
    } else {
        Add-Check 'vcpkg manifest' 'FAIL' "vcpkg.json needs a 40-digit builtin-baseline and dependencies $($requiredManifestPackages -join ', '); missing $($missingManifestPackages -join ', ')."
    }
    # Decoder-only vcpkg builds should not pick up the x265 encoder feature.
    $heifItems = @($manifest.dependencies | Where-Object {
        $_ -isnot [string] -and $_.name -eq 'libheif'
    })
    if ($heifItems.Count -ne 1 -or $heifItems[0].'default-features' -ne $false) {
        Add-Check 'HEIC decoder-only' 'FAIL' 'libheif must use default-features=false to avoid the x265 encoder.'
    } else {
        Add-Check 'HEIC decoder-only' 'PASS' 'libheif default encoder features are disabled.'
    }
} catch {
    Add-Check 'vcpkg manifest' 'FAIL' "Cannot parse $manifestPath as vcpkg manifest JSON: $($_.Exception.Message)"
}

$ninja = Get-CommandPath 'ninja.exe'
if ($ninja) {
    Add-Check 'Ninja' 'PASS' $ninja
} else {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vsInstall = if (Test-Path $vswhere) {
        & $vswhere -latest -products '*' -property installationPath
    } else {
        $null
    }
    $vsNinja = if ($vsInstall) {
        Join-Path $vsInstall 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
    } else {
        $null
    }
    if ($vsNinja -and (Test-Path $vsNinja)) {
        Add-Check 'Ninja' 'WARN' "Found at $vsNinja but not on PATH. Add its directory to PATH for shared Ninja presets."
    } else {
        Add-Check 'Ninja' 'FAIL' 'The shared presets use Ninja. Install Ninja or enable the Visual Studio CMake/Ninja component and add Ninja to PATH.'
    }
}

$compiler = Get-CommandPath 'cl.exe'
if (!$compiler) {
    Add-Check 'C++ compiler' 'FAIL' 'MSVC cl.exe is not on PATH. Use an x64 Visual Studio Developer PowerShell or configure the Visual Studio CMake project.'
} else {
    $compilerVersion = (& $compiler /Bv 2>&1 | Select-Object -First 1)
    Add-Check 'C++ compiler' 'PASS' "$compiler ($compilerVersion)"
}

$qtRoot = $env:QT_MSVC_ROOT
if (!$qtRoot) { $qtRoot = $env:QT_ROOT }
if (!$qtRoot) { $qtRoot = $env:QTDIR }
$qmake = $null
if ($qtRoot) {
    foreach ($candidate in @((Join-Path $qtRoot 'bin\qmake.exe'), (Join-Path $qtRoot 'bin\qmake'))) {
        if (Test-Path $candidate) { $qmake = $candidate; break }
    }
}
$qtVersion = Get-QtVersion $qmake
if (!$qtVersion) {
    Add-Check 'Qt 6.12.x' 'FAIL' 'Set QT_MSVC_ROOT (Windows Qt SDK), QT_ROOT, or QTDIR to the selected Qt 6.12.x MSVC installation.'
} elseif ($qtVersion -like '6.12.*') {
    Add-Check 'Qt 6.12.x' 'PASS' "$qtVersion ($qtRoot)"
} else {
    Add-Check 'Qt 6.12.x' 'FAIL' "Found Qt $qtVersion at $qtRoot. Install/select the matching Qt 6.12.x kit."
}

$tiffPlugin = if ($qtRoot) { Join-Path $qtRoot 'plugins\imageformats\qtiff.dll' } else { $null }
if ($tiffPlugin -and (Test-Path $tiffPlugin)) {
    Add-Check 'Qt Image Formats (TIFF)' 'PASS' $tiffPlugin
} else {
    Add-Check 'Qt Image Formats (TIFF)' 'FAIL' "qtiff.dll is missing under '$qtRoot\plugins\imageformats'. In Qt Maintenance Tool, add the Qt Image Formats component for the same Qt/MSVC kit; this check does not install it."
}

$vcpkgRoot = $env:VCPKG_ROOT
if (!$vcpkgRoot -or !(Test-Path (Join-Path $vcpkgRoot 'scripts\buildsystems\vcpkg.cmake'))) {
    Add-Check 'vcpkg' 'FAIL' 'Set VCPKG_ROOT to a vcpkg checkout containing scripts/buildsystems/vcpkg.cmake.'
} else {
    Add-Check 'vcpkg' 'PASS' "$vcpkgRoot (manifest baseline is read from vcpkg.json)"
}

$triplet = 'x64-windows'
$manifestPrefix = Join-Path $repoRoot "build\ide\windows-debug\vcpkg_installed\$triplet"
$classicPrefix = if ($vcpkgRoot) { Join-Path $vcpkgRoot "installed\$triplet" } else { $null }
$dependencyPrefix = $env:KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX
if (!$dependencyPrefix) {
    foreach ($candidate in @($manifestPrefix, $classicPrefix)) {
        if ($candidate -and (Test-Path $candidate)) { $dependencyPrefix = $candidate; break }
    }
}
$requiredPackages = @('libarchive', 'libzip', 'libwebp', 'libraw', 'openjpeg', 'libheif', 'libde265')
if ($dependencyPrefix -and (Test-Path $dependencyPrefix)) {
    $missingPackages = @($requiredPackages | Where-Object {
        !(Test-Path (Join-Path $dependencyPrefix "share\$_"))
    })
    if ($missingPackages.Count -eq 0) {
        Add-Check 'vcpkg libraries' 'PASS' "$($requiredPackages -join ', ') under $dependencyPrefix"
    } else {
        Add-Check 'vcpkg libraries' 'FAIL' "Missing $($missingPackages -join ', ') under $dependencyPrefix. Restore the vcpkg manifest or set KETUPAVIEW_IMAGE_FORMATS_DEPENDENCY_PREFIX to a complete x64-windows prefix."
    }
} else {
    Add-Check 'vcpkg libraries' 'WARN' "No installed x64-windows prefix found yet. CMake manifest mode restores libarchive, libzip, libwebp, libraw, openjpeg, libheif and libde265 into $manifestPrefix."
}
if ($dependencyPrefix -and (Test-Path $dependencyPrefix)) {
    $cmakeConfigs = @(
        'share\libzip\libzip-config.cmake',
        'share\WebP\WebPConfig.cmake',
        'share\libraw\librawConfig.cmake',
        'share\openjpeg\OpenJPEGConfig.cmake',
        'share\libheif\libheif-config.cmake'
    )
    $missingConfigs = @($cmakeConfigs | Where-Object {
        !(Test-Path (Join-Path $dependencyPrefix $_))
    })
    $archiveHeader = Join-Path $dependencyPrefix 'include\archive.h'
    $archiveLibrary = Join-Path $dependencyPrefix 'lib\archive.lib'
    if (!(Test-Path $archiveHeader) -or !(Test-Path $archiveLibrary)) {
        $missingConfigs += 'libarchive Find-module header/library'
    }
    if ($missingConfigs.Count -eq 0) {
        Add-Check 'CMake package discovery' 'PASS' "vcpkg WebP, libzip, LibRaw, OpenJPEG, libheif configs and libarchive files resolve under $dependencyPrefix."
    } else {
        Add-Check 'CMake package discovery' 'FAIL' "Missing $($missingConfigs -join ', ') under $dependencyPrefix. Restore the matching x64-windows manifest packages."
    }
    $pkgconf = Join-Path $dependencyPrefix 'tools\pkgconf\pkgconf.exe'
    if (Test-Path $pkgconf) {
        Add-Check 'HEIC pkgconf' 'PASS' $pkgconf
    } else {
        Add-Check 'HEIC pkgconf' 'FAIL' "Missing host pkgconf.exe under $dependencyPrefix; restore the pinned manifest."
    }
} else {
    Add-Check 'CMake package discovery' 'WARN' 'No installed prefix yet; CMake manifest mode resolves package configs during the first configure.'
}

$kdeBuildDirectory = if ($env:KETUPAVIEW_BUILD_DIR) {
    $env:KETUPAVIEW_BUILD_DIR
} else {
    Join-Path $repoRoot 'build\ide\windows-debug'
}
$kdeCache = $env:KETUPAVIEW_KDE_SOURCE_ROOT
if (!$kdeCache) {
    $buildCache = Join-Path $kdeBuildDirectory 'CMakeCache.txt'
    if (Test-Path $buildCache) {
        $sourceRootLine = Select-String -Path $buildCache -Pattern '^KETUPAVIEW_KDE_SOURCE_ROOT:PATH=' |
            Select-Object -First 1
        if ($sourceRootLine -and $sourceRootLine.Line -match '^KETUPAVIEW_KDE_SOURCE_ROOT:PATH=(.*)$') {
            $kdeCache = $Matches[1]
        }
    }
}
if (!$kdeCache) { $kdeCache = Join-Path $kdeBuildDirectory 'kfsrc' }
if ($git -and (Test-Path $kdeCache)) {
    Add-Check 'KDE KImageFormats/KArchive/ECM 6.31.0' 'PASS' "Pinned sources are cached at $kdeCache. These are CMake-managed source builds, not a separate Qt Image Formats install."
} else {
    Add-Check 'KDE KImageFormats/KArchive/ECM 6.31.0' 'WARN' 'CMake fetches the pinned KDE 6.31.0 sources on first configure; Git and network access are needed unless an existing build cache is available. KDE KImageFormats is distinct from Qt Image Formats.'
}

$formatSmoke = $null
$formatSmokeBuild = $null
$buildCandidates = @()
if ($env:KETUPAVIEW_BUILD_DIR) { $buildCandidates += $env:KETUPAVIEW_BUILD_DIR }
$buildCandidates += @(
    (Join-Path $repoRoot 'build\ide\windows-debug'),
    (Join-Path $repoRoot 'build\ide\windows-release')
)
foreach ($build in $buildCandidates) {
    foreach ($candidate in @(
        (Join-Path $build 'ketupaview_image_format_tests.exe'),
        (Join-Path $build 'Debug\ketupaview_image_format_tests.exe'),
        (Join-Path $build 'Release\ketupaview_image_format_tests.exe')
    )) {
        if (Test-Path $candidate) { $formatSmoke = $candidate; $formatSmokeBuild = $build; break }
    }
    if ($formatSmoke) { break }
}
if ($formatSmoke) {
    $savedPath = $env:PATH
    $savedPluginPath = $env:QT_PLUGIN_PATH
    $savedPluginRoot = $env:KETUPAVIEW_TEST_PLUGIN_ROOT
    $savedPlatform = $env:QT_QPA_PLATFORM
    try {
        $runtimePaths = @((Join-Path $qtRoot 'bin'),
                          (Join-Path $formatSmokeBuild 'kimageformats-prefix\bin'))
        if ($dependencyPrefix) { $runtimePaths += Join-Path $dependencyPrefix 'bin' }
        $runtimePaths += $savedPath
        $env:PATH = ($runtimePaths | Where-Object { $_ }) -join ';'
        $env:QT_PLUGIN_PATH = $formatSmokeBuild
        $env:KETUPAVIEW_TEST_PLUGIN_ROOT = $formatSmokeBuild
        $env:QT_QPA_PLATFORM = 'windows'
        $smokeOutput = @(& $formatSmoke 2>&1) -join [Environment]::NewLine
        $smokeExitCode = $LASTEXITCODE
        if ($Json) {
            [Console]::Error.WriteLine($smokeOutput)
        } else {
            Write-Output $smokeOutput
        }
        if ($smokeExitCode -eq 0) {
            Add-Check 'Qt/KImageFormats decode smoke' 'PASS' "Existing image-format test decoded fixtures using plugins from $formatSmokeBuild."
        } else {
            Add-Check 'Qt/KImageFormats decode smoke' 'FAIL' "ketupaview_image_format_tests exited with $smokeExitCode. Build/stage the selected Qt and KDE plugins, then rerun this check."
        }
    } catch {
        Add-Check 'Qt/KImageFormats decode smoke' 'FAIL' $_.Exception.Message
    } finally {
        $env:PATH = $savedPath
        $env:QT_PLUGIN_PATH = $savedPluginPath
        $env:KETUPAVIEW_TEST_PLUGIN_ROOT = $savedPluginRoot
        $env:QT_QPA_PLATFORM = $savedPlatform
    }
} else {
    Add-Check 'Qt/KImageFormats decode smoke' 'WARN' 'No built ketupaview_image_format_tests executable found. After configuring/building, run the image-format CTest to verify actual TIFF and KImageFormats decoding; a plugin directory alone is not a decode test.'
}

if ($Json) {
    [pscustomobject]@{
        platform = 'Windows'
        checks = @($checks)
        result = if ($hasFailures) { 'FAIL' } else { 'PASS' }
    } | ConvertTo-Json -Depth 5
} else {
    foreach ($check in $checks) {
        Write-Host ('{0,-5} {1}: {2}' -f $check.status, $check.name, $check.detail)
    }
    if ($hasFailures) {
        Write-Host 'Environment check failed. No software or system configuration was changed.' -ForegroundColor Red
    } else {
        Write-Host 'Required tool checks passed. Warnings identify optional post-build checks or first-configure work.' -ForegroundColor Green
    }
}

if ($hasFailures) { exit 1 }
exit 0
