#Requires -Version 5.1
# Windows uses a prebuilt, externally SHA-256-verified libmpv-2.dll.
# This module NEVER builds mpv/FFmpeg or uses a custom runtime build lock.
# Linux does not use this file: its libmpv dependency belongs to the host.

$script:KetupaViewMpvDll = 'libmpv-2.dll'
$script:KetupaViewVulkanLoaderDll = 'vulkan-1.dll'

function Read-KetupaViewKeyValueFile {
    param([Parameter(Mandatory = $true)] [string] $Path)
    $values = [ordered]@{}
    foreach ($raw in [IO.File]::ReadAllLines($Path)) {
        $line = $raw.Trim()
        if ($line -eq '' -or $line.StartsWith('#')) { continue }
        $separator = $line.IndexOf('=')
        if ($separator -lt 1) { throw "Invalid build metadata: $line" }
        $key = $line.Substring(0, $separator)
        if ($values.Contains($key)) { throw "Duplicate build metadata key: $key" }
        $values[$key] = $line.Substring($separator + 1).Trim()
    }
    return $values
}

function Get-KetupaViewFileSha256 {
    param([Parameter(Mandatory = $true)] [string] $Path)
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

function Get-KetupaViewVideoPackagePlan {
    param(
        [Parameter(Mandatory = $true)] [string] $BuildDirectory,
        [Parameter(Mandatory = $true)] [string] $DeploymentDirectory,
        [switch] $RequireVideo,
        [switch] $AllowVulkanLoaderImport
    )
    $infoPath = Join-Path $BuildDirectory 'ketupaview-video-build.txt'
    if (!(Test-Path -LiteralPath $infoPath -PathType Leaf)) {
        throw "Video feature metadata missing: $infoPath"
    }
    $info = Read-KetupaViewKeyValueFile $infoPath
    if ($info['format'] -ne '1') { throw "Unsupported video metadata in $infoPath" }
    $compiled = $info['video_compiled'] -eq '1'
    $required = $RequireVideo -or ($info['video_required'] -eq '1')
    $plan = [pscustomobject]@{
        Mode = 'image-only'
        Info = $info
        DllName = $script:KetupaViewMpvDll
        Sha256 = ''
        AllowVulkanLoaderImport = [bool]$AllowVulkanLoaderImport
    }
    if (!$compiled) {
        if ($required) { throw 'Video required but application was compiled without mpv headers.' }
        return $plan
    }
    if (!$required) {
        throw 'Windows video was compiled without -DKETUPAVIEW_REQUIRE_MPV=ON. ' +
              'Choose explicit video or image-only packaging.'
    }
    if ($info['mpv_library_name'] -ne $script:KetupaViewMpvDll) {
        throw "Unexpected Windows mpv library name: $($info['mpv_library_name'])"
    }
    $expected = $info['mpv_runtime_sha256']
    if ($expected -notmatch '^[0-9a-f]{64}$') {
        throw 'No prebuilt libmpv DLL SHA-256 in the CMake build metadata.'
    }
    $dll = Join-Path $DeploymentDirectory $script:KetupaViewMpvDll
    if (!(Test-Path -LiteralPath $dll -PathType Leaf)) {
        throw "Prebuilt libmpv DLL missing beside ketupaview.exe: $dll"
    }
    $actual = Get-KetupaViewFileSha256 $dll
    if ($actual -ne $expected) {
        throw "Staged libmpv DLL differs from CMake-selected prebuilt DLL ($expected)."
    }
    $plan.Mode = 'required'
    $plan.Sha256 = $actual
    return $plan
}

function Get-KetupaViewVideoPruneArguments {
    param([Parameter(Mandatory = $true)] $Plan)
    if ($Plan.Mode -ne 'required') { return @{} }
    $args = @{ DynamicRootDlls = @($Plan.DllName) }
    if ($Plan.AllowVulkanLoaderImport) {
        # Private experiment only: clean-machine playback tests still decide
        # whether this runtime can actually load without system Vulkan.
        $args.AllowedExternalDlls = @($script:KetupaViewVulkanLoaderDll)
    } else {
        $args.ForbiddenDlls = @($script:KetupaViewVulkanLoaderDll)
    }
    return $args
}

function Assert-KetupaViewVideoPackage {
    param(
        [Parameter(Mandatory = $true)] [string] $PackageDirectory,
        [Parameter(Mandatory = $true)] $Plan
    )
    $dll = Join-Path $PackageDirectory $Plan.DllName
    if ($Plan.Mode -ne 'required') {
        if (Test-Path -LiteralPath $dll) {
            throw 'An image-only Windows package unexpectedly contains libmpv.'
        }
        return
    }
    foreach ($name in @($Plan.DllName, 'Qt6OpenGL.dll', 'Qt6OpenGLWidgets.dll')) {
        if (!(Test-Path -LiteralPath (Join-Path $PackageDirectory $name) -PathType Leaf)) {
            throw "Video package missing $name"
        }
    }
    if ((Get-KetupaViewFileSha256 $dll) -ne $Plan.Sha256) {
        throw 'The packaged libmpv DLL differs from the verified prebuilt input.'
    }
    $inventory = Join-Path $PackageDirectory 'RUNTIME-DLLS.txt'
    if (!(Test-Path -LiteralPath $inventory) -or
        !(@(Get-Content -LiteralPath $inventory) -match "^Roots: .*\b$([regex]::Escape($Plan.DllName))")) {
        throw 'DLL pruning failed to retain libmpv as a dynamic dependency root.'
    }
}

function Assert-KetupaViewVideoPackageOptions {
    param(
        [Parameter(Mandatory = $true)] $Plan,
        [string] $NoticeDirectory
    )
    if ($Plan.Mode -ne 'required') { return }
    if (!$NoticeDirectory -or !(Test-Path -LiteralPath $NoticeDirectory -PathType Container) -or
        @(Get-ChildItem -LiteralPath $NoticeDirectory -Recurse -File).Count -eq 0) {
        throw 'Bundled libmpv requires notices from its exact upstream prebuilt package.'
    }
}

function Copy-KetupaViewVideoNotices {
    param(
        [Parameter(Mandatory = $true)] $Plan,
        [Parameter(Mandatory = $true)] [string] $LicenseDirectory,
        [string] $NoticeDirectory
    )
    if ($Plan.Mode -ne 'required') { return $null }
    $destination = Join-Path $LicenseDirectory 'mpv'
    New-Item -ItemType Directory -Path $destination -Force | Out-Null
    Get-ChildItem -LiteralPath $NoticeDirectory -Force |
        Copy-Item -Destination $destination -Recurse
    return 'libmpv notices: copied from the upstream package; verify license and corresponding-source obligations before release'
}

function Get-KetupaViewVideoBuildInfoLines {
    param([Parameter(Mandatory = $true)] $Plan)
    if ($Plan.Mode -ne 'required') {
        return @('Video playback: not included (built without mpv headers)')
    }
    $lines = @(
        'Video playback: prebuilt libmpv-2.dll bundled beside the executable',
        "libmpv DLL SHA-256: $($Plan.Sha256)",
        "mpv client API headers: $($Plan.Info['mpv_client_api_headers'])"
    )
    if ($Plan.AllowVulkanLoaderImport) {
        $lines += 'Vulkan loader: upstream prebuilt may need host vulkan-1.dll; portability not yet approved'
    }
    return $lines
}

function Invoke-KetupaViewVideoSelfCheck {
    param(
        [Parameter(Mandatory = $true)] [string] $PackageDirectory,
        [Parameter(Mandatory = $true)] [string] $VideoFile
    )
    $video = (Resolve-Path -LiteralPath $VideoFile).Path
    $exe = Join-Path $PackageDirectory 'ketupaview.exe'
    $stdout = [IO.Path]::GetTempFileName()
    $stderr = [IO.Path]::GetTempFileName()
    $saved = $env:PATH
    try {
        $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
        $args = @('--video-library-check', "`"$video`"", '--require-bundled-mpv')
        $process = Start-Process -FilePath $exe -ArgumentList $args -Wait -PassThru -NoNewWindow `
            -RedirectStandardOutput $stdout -RedirectStandardError $stderr
        $output = "$(Get-Content -LiteralPath $stdout -Raw)$(Get-Content -LiteralPath $stderr -Raw)"
    } finally {
        $env:PATH = $saved
        Remove-Item -LiteralPath $stdout, $stderr -Force -ErrorAction SilentlyContinue
    }
    Write-Host $output
    if ($process.ExitCode -ne 0) { throw "Packaged libmpv decoding failed: $($process.ExitCode)" }
    return 'Packaged prebuilt libmpv: video decoding self-check passed'
}
