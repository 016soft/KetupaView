#Requires -Version 5.1
<#
Video playback (libmpv) contract for the Windows release packager. Dot-source
this file; package-release.ps1 uses it, and tests/packaging/windows_video_package_tests.ps1
tests it.

A package is either image-only or video-required, never "whatever the build
machine had":
  - The build tree's ketupaview-video-build.txt (written by CMake,
    cmake/KetupaViewMpv.cmake) says whether libmpv was compiled in and
    whether KETUPAVIEW_REQUIRE_MPV was set.
  - Video-required (KETUPAVIEW_REQUIRE_MPV=ON, or -RequireVideo): the staged
    libmpv-2.dll must be the exact file CMake selected, must match the pinned
    input in packaging/video-runtime.lock (or the package is explicitly marked
    as an unpinned local test), is kept as a dynamic pruning root, and the
    finished package must pass `ketupaview.exe --video-library-check`.
  - Image-only: libmpv is not compiled in and no libmpv-2.dll is shipped.
  - A build that found libmpv only because it happened to be installed
    (compiled in, but not required) is rejected: reconfigure with
    -DKETUPAVIEW_REQUIRE_MPV=ON or -DKETUPAVIEW_ENABLE_MPV=OFF.
#>


$script:KetupaViewMpvDll = 'libmpv-2.dll'
# The Vulkan loader comes with the graphics driver and is missing on many
# machines (and CI runners) where OpenGL works; KetupaView renders video
# through Qt OpenGL. A release libmpv must not import it, and it is never
# shipped. Local tests with a Vulkan-enabled build (for example the shinchiro
# DLLs) pass -AllowVulkanLoaderImport, which is recorded in BUILD-INFO.
$script:KetupaViewVulkanLoaderDll = 'vulkan-1.dll'

function Read-KetupaViewKeyValueFile {
    param([Parameter(Mandatory = $true)] [string] $Path)
    $values = [ordered]@{}
    $number = 0
    foreach ($raw in [IO.File]::ReadAllLines($Path)) {
        $number++
        $line = $raw.Trim()
        if ($line -eq '' -or $line.StartsWith('#')) { continue }
        $separator = $line.IndexOf('=')
        if ($separator -lt 1) { throw "${Path}:${number}: expected key=value" }
        $key = $line.Substring(0, $separator).Trim()
        if ($values.Contains($key)) { throw "${Path}:${number}: duplicate key $key" }
        $values[$key] = $line.Substring($separator + 1).Trim()
    }
    return $values
}

function Get-KetupaViewFileSha256 {
    param([Parameter(Mandatory = $true)] [string] $Path)
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

# Decides and validates the video part of a package before anything is staged.
function Get-KetupaViewVideoPackagePlan {
    param(
        [Parameter(Mandatory = $true)] [string] $BuildDirectory,
        [Parameter(Mandatory = $true)] [string] $DeploymentDirectory,
        [Parameter(Mandatory = $true)] [string] $LockFile,
        [switch] $RequireVideo,
        [switch] $AllowUnpinnedVideoRuntime,
        [switch] $AllowVulkanLoaderImport
    )
    $infoPath = Join-Path $BuildDirectory 'ketupaview-video-build.txt'
    if (!(Test-Path -LiteralPath $infoPath -PathType Leaf)) {
        throw "Video build metadata not found: $infoPath. Reconfigure the build tree with this source revision."
    }
    $info = Read-KetupaViewKeyValueFile $infoPath
    if ($info['format'] -ne '1') { throw "Unsupported video build metadata format in $infoPath" }
    $compiled = $info['video_compiled'] -eq '1'
    $required = $RequireVideo -or ($info['video_required'] -eq '1')

    $plan = [pscustomobject]@{
        Mode = 'image-only'
        Info = $info
        DllName = $script:KetupaViewMpvDll
        Sha256 = ''
        Pinned = $false
        Lock = $null
        AllowVulkanLoaderImport = [bool]$AllowVulkanLoaderImport
    }
    if (!$compiled) {
        if ($required) {
            throw 'Video playback is required, but this build was compiled without libmpv. ' +
                  'Configure with -DKETUPAVIEW_ENABLE_MPV=ON -DKETUPAVIEW_REQUIRE_MPV=ON and KETUPAVIEW_MPV_ROOT.'
        }
        return $plan
    }
    if (!$required) {
        throw 'This build compiled libmpv in because it was found, but KETUPAVIEW_REQUIRE_MPV is OFF, ' +
              'so the package contents would depend on the build machine. Reconfigure with ' +
              '-DKETUPAVIEW_REQUIRE_MPV=ON (video package) or -DKETUPAVIEW_ENABLE_MPV=OFF (image-only package), ' +
              'or pass -RequireVideo.'
    }
    $plan.Mode = 'required'
    if ($info['mpv_library_name'] -ne $script:KetupaViewMpvDll) {
        throw "The build loads '$($info['mpv_library_name'])', expected $($script:KetupaViewMpvDll)."
    }
    $expected = $info['mpv_runtime_sha256']
    if ($expected -notmatch '^[0-9a-f]{64}$') {
        throw "The video build metadata has no libmpv digest; reconfigure with KETUPAVIEW_MPV_ROOT set."
    }
    $deployed = Join-Path $DeploymentDirectory $script:KetupaViewMpvDll
    if (!(Test-Path -LiteralPath $deployed -PathType Leaf)) {
        throw "Video playback is required, but $($script:KetupaViewMpvDll) is not next to ketupaview.exe: $deployed"
    }
    $actual = Get-KetupaViewFileSha256 $deployed
    if ($actual -ne $expected) {
        throw "$deployed (SHA-256 $actual) is not the libmpv CMake selected " +
              "($($info['mpv_runtime_path']), SHA-256 $expected); rebuild or reconfigure."
    }
    $plan.Sha256 = $actual

    $lock = Read-KetupaViewKeyValueFile $LockFile
    $platform = 'windows-x64'
    $status = $lock["$platform.status"]
    if ($status -eq 'pinned') {
        if ($lock["$platform.library_sha256"] -ne $actual) {
            throw "$($script:KetupaViewMpvDll) (SHA-256 $actual) does not match the pinned input in " +
                  "$LockFile ($($lock["$platform.library_sha256"]), $($lock["$platform.build_identity"]))."
        }
        $plan.Pinned = $true
        if ($AllowVulkanLoaderImport) {
            throw '-AllowVulkanLoaderImport is only for unpinned local test packages; ' +
                  'a pinned release input must not require the Vulkan loader.'
        }
    } elseif ($status -eq 'unresolved') {
        if (!$AllowUnpinnedVideoRuntime) {
            throw "The Windows video runtime is not pinned in $LockFile yet. Pass " +
                  '-AllowUnpinnedVideoRuntime only for a local test package; it is recorded as unpinned.'
        }
    } else {
        throw "Invalid $platform.status '$status' in $LockFile"
    }
    $plan.Lock = $lock
    return $plan
}

# prune-runtime.ps1 arguments for the video part of the package.
function Get-KetupaViewVideoPruneArguments {
    param([Parameter(Mandatory = $true)] $Plan)
    if ($Plan.Mode -ne 'required') { return @{} }
    # libmpv-2.dll is opened with LoadLibrary, so no import table names it.
    $arguments = @{ DynamicRootDlls = @($Plan.DllName) }
    if ($Plan.AllowVulkanLoaderImport) {
        $arguments.AllowedExternalDlls = @($script:KetupaViewVulkanLoaderDll)
    } else {
        $arguments.ForbiddenDlls = @($script:KetupaViewVulkanLoaderDll)
    }
    return $arguments
}

# Checks the finished, pruned package against the plan.
function Assert-KetupaViewVideoPackage {
    param(
        [Parameter(Mandatory = $true)] [string] $PackageDirectory,
        [Parameter(Mandatory = $true)] $Plan
    )
    $packaged = Join-Path $PackageDirectory $Plan.DllName
    if ($Plan.Mode -ne 'required') {
        if (Test-Path -LiteralPath $packaged) {
            throw "An image-only package must not contain $($Plan.DllName)."
        }
        return
    }
    foreach ($relative in @($Plan.DllName, 'Qt6OpenGL.dll', 'Qt6OpenGLWidgets.dll')) {
        if (!(Test-Path -LiteralPath (Join-Path $PackageDirectory $relative) -PathType Leaf)) {
            throw "Video package is missing required runtime file: $relative"
        }
    }
    $actual = Get-KetupaViewFileSha256 $packaged
    if ($actual -ne $Plan.Sha256) {
        throw "Packaged $($Plan.DllName) (SHA-256 $actual) is not the verified input ($($Plan.Sha256))."
    }
    $inventory = Join-Path $PackageDirectory 'RUNTIME-DLLS.txt'
    if (!(Test-Path -LiteralPath $inventory) -or
        !(@(Get-Content -LiteralPath $inventory) -match "^Roots: .*\b$([regex]::Escape($Plan.DllName))")) {
        throw "RUNTIME-DLLS.txt does not list $($Plan.DllName) as a dependency root."
    }
}

# Release guards, checked before anything is staged: a pinned video package
# always runs the packaged self-checks and ships the input's notices. The
# relaxations stay available for unpinned local test packages.
function Assert-KetupaViewVideoPackageOptions {
    param(
        [Parameter(Mandatory = $true)] $Plan,
        [switch] $SkipVideoSelfCheck,
        [string] $NoticeDirectory
    )
    if ($Plan.Mode -ne 'required') { return }
    if ($NoticeDirectory -and !(Test-Path -LiteralPath $NoticeDirectory -PathType Container)) {
        throw "-VideoRuntimeNotices is not a directory: $NoticeDirectory"
    }
    if (!$Plan.Pinned) { return }
    if ($SkipVideoSelfCheck) {
        throw '-SkipVideoSelfCheck is only for unpinned local test packages; a pinned video ' +
              'package must pass the packaged self-checks.'
    }
    if (!$NoticeDirectory) {
        throw 'A pinned video package needs -VideoRuntimeNotices with the license notices of ' +
              'the libmpv/FFmpeg input.'
    }
    if (@(Get-ChildItem -LiteralPath $NoticeDirectory -Recurse -File).Count -eq 0) {
        throw "-VideoRuntimeNotices contains no files: $NoticeDirectory"
    }
}

# Copies notices supplied with the verified input; returns the BUILD-INFO line.
function Copy-KetupaViewVideoNotices {
    param(
        [Parameter(Mandatory = $true)] $Plan,
        [Parameter(Mandatory = $true)] [string] $LicenseDirectory,
        [string] $NoticeDirectory
    )
    if ($Plan.Mode -ne 'required') { return $null }
    if (!$NoticeDirectory -and $Plan.Pinned) {
        throw 'A pinned video package needs -VideoRuntimeNotices.'
    }
    if (!$NoticeDirectory) {
        return 'mpv/FFmpeg notices: NOT STAGED (no -VideoRuntimeNotices); release blocker'
    }
    $source = (Resolve-Path -LiteralPath $NoticeDirectory).Path
    $destination = Join-Path $LicenseDirectory 'mpv'
    New-Item -ItemType Directory -Path $destination | Out-Null
    Get-ChildItem -LiteralPath $source -Force | Copy-Item -Destination $destination -Recurse
    $count = @(Get-ChildItem -LiteralPath $destination -Recurse -File).Count
    if ($count -eq 0) { throw "No notice files found in $source" }
    return "mpv/FFmpeg notices: $count file(s) from the supplied input in licenses/mpv " +
           '(completeness not verified automatically)'
}

function Get-KetupaViewVideoBuildInfoLines {
    param([Parameter(Mandatory = $true)] $Plan)
    if ($Plan.Mode -ne 'required') {
        return @('Video playback: not included (built without libmpv; KETUPAVIEW_ENABLE_MPV=OFF or not found)')
    }
    $lines = @(
        'Video playback: included; libmpv-2.dll is opened at run time from the application directory',
        "libmpv runtime: $($Plan.DllName), SHA-256 $($Plan.Sha256), client API headers $($Plan.Info['mpv_client_api_headers'])"
    )
    $lock = $Plan.Lock
    if ($Plan.Pinned) {
        $lines += "libmpv input: $($lock['windows-x64.build_identity']) (mpv $($lock['windows-x64.mpv_version']), " +
                  "FFmpeg $($lock['windows-x64.ffmpeg_version']))"
        $lines += "libmpv input archive: $($lock['windows-x64.archive_url']), SHA-256 $($lock['windows-x64.archive_sha256'])"
        $lines += "libmpv license: $($lock['windows-x64.license']); corresponding source: $($lock['windows-x64.corresponding_source'])"
        $lines += "libmpv build recipe: $($lock['windows-x64.build_recipe'])"
    } else {
        $lines += 'libmpv input: UNPINNED local test input from KETUPAVIEW_MPV_ROOT; ' +
                  'packaging/video-runtime.lock is unresolved, so this package is not a release candidate'
    }
    if ($Plan.AllowVulkanLoaderImport) {
        $lines += 'Vulkan loader: libmpv-2.dll may import vulkan-1.dll (-AllowVulkanLoaderImport; local test only)'
    } else {
        $lines += 'Vulkan loader: not required (libmpv-2.dll and its staged imports do not import vulkan-1.dll)'
    }
    return $lines
}

# Runs the packaged executable's strict video self-check with a PATH that only
# contains Windows, so nothing outside the package can stand in for it.
function Invoke-KetupaViewVideoSelfCheck {
    param(
        [Parameter(Mandatory = $true)] [string] $PackageDirectory,
        [Parameter(Mandatory = $true)] [string] $VideoFile,
        [switch] $RequireDecoderOnly
    )
    $video = (Resolve-Path -LiteralPath $VideoFile).Path
    $exe = Join-Path $PackageDirectory 'ketupaview.exe'
    $stdout = [IO.Path]::GetTempFileName()
    $stderr = [IO.Path]::GetTempFileName()
    $savedPath = $env:PATH
    try {
        $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
        $checkArguments = @('--video-library-check', "`"$video`"", '--require-bundled-mpv')
        if ($RequireDecoderOnly) { $checkArguments += '--require-decoder-only' }
        $process = Start-Process -FilePath $exe -Wait -PassThru -NoNewWindow `
            -ArgumentList $checkArguments `
            -RedirectStandardOutput $stdout -RedirectStandardError $stderr
        $output = "$(Get-Content -LiteralPath $stdout -Raw)$(Get-Content -LiteralPath $stderr -Raw)"
    } finally {
        $env:PATH = $savedPath
        Remove-Item -LiteralPath $stdout, $stderr -Force -ErrorAction SilentlyContinue
    }
    Write-Host $output
    if ($process.ExitCode -ne 0) {
        throw "The packaged video self-check failed with exit code $($process.ExitCode)."
    }
    $shown = @($checkArguments | ForEach-Object { if ($_ -eq "`"$video`"") { Split-Path -Leaf $video } else { $_ } })
    return "Packaged video self-check: passed (ketupaview.exe $($shown -join ' '))"
}
