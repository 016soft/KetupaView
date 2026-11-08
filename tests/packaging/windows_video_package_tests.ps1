#Requires -Version 5.1
param([Parameter(Mandatory = $true)] [string] $WorkDirectory)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
. (Join-Path $PSScriptRoot '..\..\packaging\windows\video-runtime.ps1')

function Assert-Throws([scriptblock] $Action, [string] $Description) {
    $threw = $false
    try { & $Action } catch { $threw = $true }
    if (!$threw) { throw "Expected failure: $Description" }
}

New-Item -ItemType Directory -Path $WorkDirectory -Force | Out-Null
$work = Join-Path $WorkDirectory ([guid]::NewGuid().ToString('N'))
$build = Join-Path $work 'build'
$package = Join-Path $work 'package'
$notices = Join-Path $work 'notices'
foreach ($dir in @($build, $package, $notices)) {
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
}
try {
    $dll = Join-Path $build 'libmpv-2.dll'
    Set-Content -LiteralPath $dll -Value 'test-only prebuilt DLL fixture' -Encoding Ascii
    $sha = Get-KetupaViewFileSha256 $dll
    @(
        'format=1', 'video_enabled=1', 'video_required=1', 'video_compiled=1',
        'mpv_library_name=libmpv-2.dll',
        "mpv_runtime_path=$dll", "mpv_runtime_sha256=$sha",
        'mpv_client_api_headers=2.5'
    ) | Set-Content -LiteralPath (Join-Path $build 'ketupaview-video-build.txt') -Encoding Ascii

    $plan = Get-KetupaViewVideoPackagePlan -BuildDirectory $build -DeploymentDirectory $build
    if ($plan.Mode -ne 'required' -or $plan.Sha256 -ne $sha) {
        throw 'Prebuilt video plan did not retain the selected DLL SHA-256.'
    }
    $prune = Get-KetupaViewVideoPruneArguments -Plan $plan
    if ($prune.DynamicRootDlls -notcontains 'libmpv-2.dll') {
        throw 'libmpv is not retained as a DLL pruning root.'
    }
    Assert-Throws { Assert-KetupaViewVideoPackageOptions -Plan $plan } 'missing notices'
    Set-Content -LiteralPath (Join-Path $notices 'NOTICE.txt') -Value 'test fixture only'
    Assert-KetupaViewVideoPackageOptions -Plan $plan -NoticeDirectory $notices
    Copy-Item $dll -Destination $package
    foreach ($name in 'Qt6OpenGL.dll', 'Qt6OpenGLWidgets.dll') {
        Set-Content -LiteralPath (Join-Path $package $name) -Value 'test fixture'
    }
    'Roots: ketupaview.exe, libmpv-2.dll' |
        Set-Content -LiteralPath (Join-Path $package 'RUNTIME-DLLS.txt')
    Assert-KetupaViewVideoPackage -PackageDirectory $package -Plan $plan
    Set-Content -LiteralPath (Join-Path $package 'libmpv-2.dll') -Value 'tampered'
    Assert-Throws { Assert-KetupaViewVideoPackage -PackageDirectory $package -Plan $plan } 'modified DLL'

    $missing = Join-Path $work 'missing'
    New-Item -ItemType Directory -Path $missing | Out-Null
    Assert-Throws {
        Get-KetupaViewVideoPackagePlan -BuildDirectory $build -DeploymentDirectory $missing
    } 'missing prebuilt DLL'

    $info = Join-Path $build 'ketupaview-video-build.txt'
    # First verify inconsistent build metadata fails closed: compilation is
    # disabled but the build still declares video as mandatory.
    (Get-Content -LiteralPath $info) -replace '^video_compiled=1
    Write-Host 'PASS: prebuilt DLL integrity, notices, pruning and no-video packaging contracts.'
} finally {
    Remove-Item -LiteralPath $work -Force -Recurse -ErrorAction SilentlyContinue
}
, 'video_compiled=0' |
        Set-Content -LiteralPath $info
    Assert-Throws {
        Get-KetupaViewVideoPackagePlan -BuildDirectory $build -DeploymentDirectory $missing
    } 'video required in metadata but not compiled'

    # Now model an actual image-only CMake build: both compilation and the
    # build-time requirement are off. Do not relax the production plan validator.
    (Get-Content -LiteralPath $info) |
        ForEach-Object {
            $_ -replace '^video_enabled=1
    Write-Host 'PASS: prebuilt DLL integrity, notices, pruning and no-video packaging contracts.'
} finally {
    Remove-Item -LiteralPath $work -Force -Recurse -ErrorAction SilentlyContinue
}
, 'video_enabled=0' `
               -replace '^video_required=1
    Write-Host 'PASS: prebuilt DLL integrity, notices, pruning and no-video packaging contracts.'
} finally {
    Remove-Item -LiteralPath $work -Force -Recurse -ErrorAction SilentlyContinue
}
, 'video_required=0' `
               -replace '^mpv_library_name=libmpv-2.dll
    Write-Host 'PASS: prebuilt DLL integrity, notices, pruning and no-video packaging contracts.'
} finally {
    Remove-Item -LiteralPath $work -Force -Recurse -ErrorAction SilentlyContinue
}
, 'mpv_library_name=' `
               -replace '^mpv_runtime_path=.*
    Write-Host 'PASS: prebuilt DLL integrity, notices, pruning and no-video packaging contracts.'
} finally {
    Remove-Item -LiteralPath $work -Force -Recurse -ErrorAction SilentlyContinue
}
, 'mpv_runtime_path=' `
               -replace '^mpv_runtime_sha256=.*
    Write-Host 'PASS: prebuilt DLL integrity, notices, pruning and no-video packaging contracts.'
} finally {
    Remove-Item -LiteralPath $work -Force -Recurse -ErrorAction SilentlyContinue
}
, 'mpv_runtime_sha256=' `
               -replace '^mpv_client_api_headers=.*
    Write-Host 'PASS: prebuilt DLL integrity, notices, pruning and no-video packaging contracts.'
} finally {
    Remove-Item -LiteralPath $work -Force -Recurse -ErrorAction SilentlyContinue
}
, 'mpv_client_api_headers='
        } | Set-Content -LiteralPath $info
    $image = Get-KetupaViewVideoPackagePlan -BuildDirectory $build -DeploymentDirectory $missing
    if ($image.Mode -ne 'image-only') { throw 'No-video build should remain image-only.' }
    Assert-Throws {
        Get-KetupaViewVideoPackagePlan -BuildDirectory $build -DeploymentDirectory $missing -RequireVideo
    } 'video required but not compiled'
    Write-Host 'PASS: prebuilt DLL integrity, notices, pruning and no-video packaging contracts.'
} finally {
    Remove-Item -LiteralPath $work -Force -Recurse -ErrorAction SilentlyContinue
}
