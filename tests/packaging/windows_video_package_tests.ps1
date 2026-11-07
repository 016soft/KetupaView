#Requires -Version 5.1
<#
Tests for the Windows video packaging rules:
  - prune-runtime.ps1 keeps a LoadLibrary-only root (libmpv-2.dll) and its
    staged imports, prunes unrelated DLLs, and refuses incomplete runtimes;
  - video-runtime.ps1 decides image-only versus video-required packages from
    the build metadata and the lock file, and validates finished packages.
The pruning cases compile a small synthetic DLL graph with MSVC (cl.exe,
lib.exe, dumpbin.exe from a Visual Studio developer environment, as CTest
on the Windows VM provides).
#>
[CmdletBinding()]
param([Parameter(Mandatory = $true)] [string] $WorkDirectory)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$prune = Join-Path $root 'packaging\windows\prune-runtime.ps1'
. (Join-Path $root 'packaging\windows\video-runtime.ps1')

# A fixed folder in the build tree, recreated on every run.
$work = [IO.Path]::GetFullPath($WorkDirectory)
if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force }
New-Item -ItemType Directory -Path $work | Out-Null

$script:failures = 0
function Test-Case([string] $Description, [scriptblock] $Body, [string] $ExpectError) {
    try {
        & $Body | Out-Null
        if ($ExpectError) {
            Write-Host "FAIL: $Description (no error, expected '$ExpectError')"
            $script:failures++
        } else {
            Write-Host "PASS: $Description"
        }
    } catch {
        $message = $_.Exception.Message
        if ($ExpectError -and $message -like "*$ExpectError*") {
            Write-Host "PASS: $Description"
        } else {
            Write-Host "FAIL: $Description ($message)"
            $script:failures++
        }
    }
}
function Assert-True([bool] $Condition, [string] $Message) { if (!$Condition) { throw $Message } }

# --- Synthetic DLL graph ------------------------------------------------------
# ketupaview.exe imports dep0..dep9; libmpv-2.dll is not imported by anything
# and imports mpvdep.dll (which imports mpvdep2.dll) and the Vulkan loader.
$sources = Join-Path $work 'sources'
New-Item -ItemType Directory -Path $sources | Out-Null
Push-Location $sources
try {
    function Invoke-Tool([string] $Tool, [string[]] $Arguments) {
        $output = & $Tool @Arguments 2>&1 | Out-String
        if ($LASTEXITCODE -ne 0) { throw "$Tool $($Arguments -join ' ') failed: $output" }
    }
    function New-Dll([string] $Name, [string[]] $Imports = @()) {
        $symbol = $Name -replace '[^A-Za-z0-9]', '_'
        $calls = ($Imports | ForEach-Object {
            $import = $_ -replace '[^A-Za-z0-9]', '_'
            "__declspec(dllimport) int f_$import(void);"
        }) -join "`n"
        $body = ($Imports | ForEach-Object { "f_$($_ -replace '[^A-Za-z0-9]', '_')()" }) -join ' + '
        if (!$body) { $body = '0' }
        Set-Content -LiteralPath "$Name.c" -Value @"
$calls
__declspec(dllexport) int f_$symbol(void) { return 1 + $body; }
"@
        $libs = @($Imports | ForEach-Object { "$_.lib" })
        Invoke-Tool 'cl.exe' (@('/nologo', '/LD', "$Name.c", "/Fe:$Name.dll", '/link') + $libs)
    }
    Set-Content -LiteralPath 'vulkan-1.def' -Value "LIBRARY vulkan-1.dll`nEXPORTS`n  f_vulkan_1"
    Invoke-Tool 'lib.exe' @('/nologo', '/def:vulkan-1.def', '/out:vulkan-1.lib', '/machine:x64')
    New-Dll 'mpvdep2'
    New-Dll 'mpvdep' @('mpvdep2')
    New-Dll 'libmpv-2' @('mpvdep', 'vulkan-1')
    New-Dll 'unrelated'
    $deps = 0..9 | ForEach-Object { "dep$_" }
    foreach ($dep in $deps) { New-Dll $dep }
    $declarations = ($deps | ForEach-Object { "__declspec(dllimport) int f_$_(void);" }) -join "`n"
    $sum = ($deps | ForEach-Object { "f_$_()" }) -join ' + '
    Set-Content -LiteralPath 'ketupaview.c' -Value "$declarations`nint main(void) { return $sum; }"
    Invoke-Tool 'cl.exe' (@('/nologo', 'ketupaview.c', '/Fe:ketupaview.exe', '/link') +
                          @($deps | ForEach-Object { "$_.lib" }))
} finally {
    Pop-Location
}
$staged = @('ketupaview.exe', 'libmpv-2.dll', 'mpvdep.dll', 'mpvdep2.dll', 'unrelated.dll') +
          @($deps | ForEach-Object { "$_.dll" })
$caseNumber = 0
function New-StagedPackage([string[]] $Omit = @()) {
    $script:caseNumber++
    $directory = Join-Path $work "package-$($script:caseNumber)"
    New-Item -ItemType Directory -Path $directory | Out-Null
    foreach ($file in $staged) {
        if ($Omit -notcontains $file) { Copy-Item -LiteralPath (Join-Path $sources $file) -Destination $directory }
    }
    return $directory
}

Test-Case 'libmpv-2.dll survives as a dynamic root with its staged imports' {
    $package = New-StagedPackage
    & $prune -PackageDirectory $package -DynamicRootDlls 'libmpv-2.dll' -AllowedExternalDlls 'vulkan-1.dll' | Out-Null
    foreach ($kept in @('libmpv-2.dll', 'mpvdep.dll', 'mpvdep2.dll', 'dep0.dll', 'dep9.dll')) {
        Assert-True (Test-Path (Join-Path $package $kept)) "$kept was pruned"
    }
    Assert-True (!(Test-Path (Join-Path $package 'unrelated.dll'))) 'unrelated.dll was kept'
    $inventory = Get-Content (Join-Path $package 'RUNTIME-DLLS.txt')
    Assert-True ([bool]($inventory -match '^Roots: .*libmpv-2\.dll')) 'RUNTIME-DLLS.txt lacks the libmpv root'
    Assert-True ([bool]($inventory -match 'staged imports kept: mpvdep\.dll, mpvdep2\.dll')) 'RUNTIME-DLLS.txt lacks the libmpv closure'
    Assert-True ([bool]($inventory -match 'expected from Windows or the graphics driver: .*vulkan-1\.dll')) 'RUNTIME-DLLS.txt lacks the external imports'
    Assert-True ([bool]($inventory -match '^libmpv-2\.dll$')) 'RUNTIME-DLLS.txt does not list the staged DLL'
}
Test-Case 'without a dynamic root, libmpv-2.dll is pruned (the bug being guarded)' {
    $package = New-StagedPackage
    & $prune -PackageDirectory $package | Out-Null
    Assert-True (!(Test-Path (Join-Path $package 'libmpv-2.dll'))) 'libmpv-2.dll unexpectedly kept'
    Assert-True (!(Test-Path (Join-Path $package 'mpvdep.dll'))) 'mpvdep.dll unexpectedly kept'
    $inventory = Get-Content (Join-Path $package 'RUNTIME-DLLS.txt')
    Assert-True ([bool]($inventory -match '^Roots: ketupaview\.exe, imageformats, platforms, iconengines, styles$')) 'image-only roots changed'
}
Test-Case 'a dynamic root that is not staged is an error' {
    & $prune -PackageDirectory (New-StagedPackage -Omit 'libmpv-2.dll') -DynamicRootDlls 'libmpv-2.dll' | Out-Null
} 'Dynamic root DLL is not staged'
Test-Case 'a missing transitive import of libmpv is an error' {
    & $prune -PackageDirectory (New-StagedPackage -Omit 'mpvdep2.dll') -DynamicRootDlls 'libmpv-2.dll' `
        -AllowedExternalDlls 'vulkan-1.dll' | Out-Null
} 'libmpv-2.dll needs mpvdep2.dll'
if (!(Test-Path (Join-Path ([Environment]::SystemDirectory) 'vulkan-1.dll'))) {
    Test-Case 'the Vulkan loader must be explicitly allowed when Windows lacks it' {
        & $prune -PackageDirectory (New-StagedPackage) -DynamicRootDlls 'libmpv-2.dll' | Out-Null
    } 'libmpv-2.dll needs vulkan-1.dll'
} else {
    Write-Host 'SKIP: this machine has vulkan-1.dll, so the not-allowed external case cannot be shown'
}

Test-Case 'a release runtime that imports the Vulkan loader is refused' {
    & $prune -PackageDirectory (New-StagedPackage) -DynamicRootDlls 'libmpv-2.dll' `
        -ForbiddenDlls 'vulkan-1.dll' | Out-Null
} 'libmpv-2.dll needs vulkan-1.dll (through libmpv-2.dll), which a release runtime must not require'
Test-Case 'a Vulkan loader copied into the package is refused' {
    $package = New-StagedPackage
    Copy-Item -LiteralPath (Join-Path $sources 'unrelated.dll') -Destination (Join-Path $package 'vulkan-1.dll')
    & $prune -PackageDirectory $package -DynamicRootDlls 'libmpv-2.dll' -AllowedExternalDlls 'vulkan-1.dll' `
        -ForbiddenDlls 'vulkan-1.dll' | Out-Null
} 'vulkan-1.dll must not be shipped'

# --- Package plan and validation ---------------------------------------------
$fakeDll = Join-Path $work 'fake-libmpv-2.dll'
Set-Content -LiteralPath $fakeDll -Value 'fake libmpv'
$fakeSha = Get-KetupaViewFileSha256 $fakeDll
$lockText = Get-Content -Raw -LiteralPath (Join-Path $root 'packaging\video-runtime.lock')
function New-BuildTree([string] $Compiled, [string] $Required, [switch] $WithDll, [string] $Sha = $fakeSha) {
    $script:caseNumber++
    $build = Join-Path $work "build-$($script:caseNumber)"
    New-Item -ItemType Directory -Path $build | Out-Null
    $runtime = if ($Compiled -eq '1') { $fakeDll } else { '' }
    $digest = if ($Compiled -eq '1') { $Sha } else { '' }
    $name = if ($Compiled -eq '1') { 'libmpv-2.dll' } else { '' }
    Set-Content -LiteralPath (Join-Path $build 'ketupaview-video-build.txt') -Value @(
        'format=1', 'video_enabled=1', "video_required=$Required", "video_compiled=$Compiled",
        "mpv_library_name=$name", "mpv_runtime_path=$runtime", "mpv_runtime_sha256=$digest",
        'mpv_client_api_headers=2.5')
    if ($WithDll) { Copy-Item -LiteralPath $fakeDll -Destination (Join-Path $build 'libmpv-2.dll') }
    return $build
}
function New-Lock([string] $Text) {
    $script:caseNumber++
    $path = Join-Path $work "video-runtime-$($script:caseNumber).lock"
    Set-Content -LiteralPath $path -Value $Text -NoNewline
    return $path
}
$unresolvedLock = New-Lock $lockText
function Get-Plan([string] $Build, [string] $Lock = $unresolvedLock, [switch] $RequireVideo, [switch] $Allow) {
    Get-KetupaViewVideoPackagePlan -BuildDirectory $Build -DeploymentDirectory $Build -LockFile $Lock `
        -RequireVideo:$RequireVideo -AllowUnpinnedVideoRuntime:$Allow
}

Test-Case 'an image-only build packages without video' {
    $plan = Get-Plan (New-BuildTree '0' '0')
    Assert-True ($plan.Mode -eq 'image-only') "mode $($plan.Mode)"
    Assert-True (@(Get-KetupaViewVideoBuildInfoLines $plan)[0] -like 'Video playback: not included*') 'BUILD-INFO line'
}
Test-Case '-RequireVideo rejects a build without libmpv' {
    Get-Plan (New-BuildTree '0' '0') -RequireVideo
} 'compiled without libmpv'
Test-Case 'a build that only happened to find libmpv is rejected' {
    Get-Plan (New-BuildTree '1' '0' -WithDll)
} 'KETUPAVIEW_REQUIRE_MPV is OFF'
Test-Case 'a video-required build without libmpv-2.dll beside the executable is rejected' {
    Get-Plan (New-BuildTree '1' '1') -Allow
} 'is not next to ketupaview.exe'
Test-Case 'a staged libmpv-2.dll that differs from the configured input is rejected' {
    Get-Plan (New-BuildTree '1' '1' -WithDll -Sha ('0' * 64)) -Allow
} 'is not the libmpv CMake selected'
Test-Case 'an unpinned runtime needs an explicit local-test switch' {
    Get-Plan (New-BuildTree '1' '1' -WithDll)
} 'not pinned'
Test-Case 'an explicitly unpinned local test package is marked as such' {
    $plan = Get-Plan (New-BuildTree '1' '1' -WithDll) -Allow
    Assert-True ($plan.Mode -eq 'required' -and !$plan.Pinned) 'plan'
    $lines = Get-KetupaViewVideoBuildInfoLines $plan
    Assert-True ([bool]($lines -match "SHA-256 $fakeSha")) 'digest missing from BUILD-INFO'
    Assert-True ([bool]($lines -match 'UNPINNED local test input')) 'unpinned marker missing'
}
$pinned = $lockText -replace 'windows-x64\.status=unresolved', 'windows-x64.status=pinned' `
    -replace 'windows-x64\.build_identity=', 'windows-x64.build_identity=test-build-1' `
    -replace 'windows-x64\.library_sha256=', "windows-x64.library_sha256=$fakeSha"
Test-Case 'a pinned runtime with the matching digest is accepted and recorded' {
    $plan = Get-Plan (New-BuildTree '1' '1' -WithDll) -Lock (New-Lock $pinned)
    Assert-True $plan.Pinned 'not pinned'
    Assert-True ([bool]((Get-KetupaViewVideoBuildInfoLines $plan) -match 'libmpv input: test-build-1')) 'identity missing'
}
Test-Case 'a pinned runtime with another digest is rejected' {
    Get-Plan (New-BuildTree '1' '1' -WithDll) -Lock (New-Lock ($pinned -replace $fakeSha, ('f' * 64)))
} 'does not match the pinned input'
Test-Case 'a pinned runtime cannot be packaged with -AllowVulkanLoaderImport' {
    Get-KetupaViewVideoPackagePlan -BuildDirectory ($b = New-BuildTree '1' '1' -WithDll) -DeploymentDirectory $b `
        -LockFile (New-Lock $pinned) -AllowVulkanLoaderImport
} 'only for unpinned local test packages'
Test-Case 'pruning forbids the Vulkan loader unless a local test allows it' {
    $plan = Get-Plan (New-BuildTree '1' '1' -WithDll) -Allow
    $arguments = Get-KetupaViewVideoPruneArguments $plan
    Assert-True (($arguments.DynamicRootDlls -join ',') -eq 'libmpv-2.dll') 'dynamic root'
    Assert-True (($arguments.ForbiddenDlls -join ',') -eq 'vulkan-1.dll') 'vulkan not forbidden'
    Assert-True (!$arguments.ContainsKey('AllowedExternalDlls')) 'vulkan allowed by default'
    Assert-True ([bool]((Get-KetupaViewVideoBuildInfoLines $plan) -match '^Vulkan loader: not required')) 'BUILD-INFO Vulkan line'
    $local = Get-KetupaViewVideoPackagePlan -BuildDirectory ($b = New-BuildTree '1' '1' -WithDll) -DeploymentDirectory $b `
        -LockFile $unresolvedLock -AllowUnpinnedVideoRuntime -AllowVulkanLoaderImport
    $arguments = Get-KetupaViewVideoPruneArguments $local
    Assert-True (($arguments.AllowedExternalDlls -join ',') -eq 'vulkan-1.dll') 'local test cannot allow vulkan'
    Assert-True ([bool]((Get-KetupaViewVideoBuildInfoLines $local) -match 'local test only')) 'BUILD-INFO local Vulkan line'
    Assert-True ((Get-KetupaViewVideoPruneArguments (Get-Plan (New-BuildTree '0' '0'))).Count -eq 0) 'image-only pruning changed'
}
$notices = Join-Path $work 'notices'
New-Item -ItemType Directory -Path (Join-Path $notices 'FFmpeg') | Out-Null
Set-Content -LiteralPath (Join-Path $notices 'FFmpeg\COPYING.LGPLv2.1') -Value 'LGPL notice'
$emptyNotices = Join-Path $work 'empty-notices'
New-Item -ItemType Directory -Path $emptyNotices | Out-Null
$pinnedPlan = Get-Plan (New-BuildTree '1' '1' -WithDll) -Lock (New-Lock $pinned)
$unpinnedPlan = Get-Plan (New-BuildTree '1' '1' -WithDll) -Allow
Test-Case 'a pinned package with notices and the self-check passes the release guards' {
    Assert-KetupaViewVideoPackageOptions -Plan $pinnedPlan -NoticeDirectory $notices
}
Test-Case 'a pinned package cannot skip the packaged self-check' {
    Assert-KetupaViewVideoPackageOptions -Plan $pinnedPlan -NoticeDirectory $notices -SkipVideoSelfCheck
} '-SkipVideoSelfCheck is only for unpinned local test packages'
Test-Case 'a pinned package needs notices' {
    Assert-KetupaViewVideoPackageOptions -Plan $pinnedPlan
} 'needs -VideoRuntimeNotices'
Test-Case 'a pinned package rejects an empty notices directory' {
    Assert-KetupaViewVideoPackageOptions -Plan $pinnedPlan -NoticeDirectory $emptyNotices
} 'contains no files'
Test-Case 'a missing notices directory is rejected' {
    Assert-KetupaViewVideoPackageOptions -Plan $unpinnedPlan -NoticeDirectory (Join-Path $work 'no-notices')
} 'is not a directory'
Test-Case 'an unpinned test package may skip the self-check without notices' {
    Assert-KetupaViewVideoPackageOptions -Plan $unpinnedPlan -SkipVideoSelfCheck
    $licenses = Join-Path $work 'licenses-unpinned'
    New-Item -ItemType Directory -Path $licenses | Out-Null
    $line = Copy-KetupaViewVideoNotices -Plan $unpinnedPlan -LicenseDirectory $licenses
    Assert-True ($line -like '*NOT STAGED*release blocker') "notice line: $line"
}
Test-Case 'a pinned package copies its notices into licenses/mpv' {
    $licenses = Join-Path $work 'licenses-pinned'
    New-Item -ItemType Directory -Path $licenses | Out-Null
    $line = Copy-KetupaViewVideoNotices -Plan $pinnedPlan -LicenseDirectory $licenses -NoticeDirectory $notices
    Assert-True (Test-Path (Join-Path $licenses 'mpv\FFmpeg\COPYING.LGPLv2.1')) 'notice not copied'
    Assert-True ($line -like '*1 file(s)*completeness not verified*') "notice line: $line"
}
Test-Case 'copying notices for a pinned package without notices fails' {
    $licenses = Join-Path $work 'licenses-pinned-missing'
    New-Item -ItemType Directory -Path $licenses | Out-Null
    Copy-KetupaViewVideoNotices -Plan $pinnedPlan -LicenseDirectory $licenses
} 'needs -VideoRuntimeNotices'
Test-Case 'a build configured with KETUPAVIEW_REQUIRE_MPV=ON is video-required without -RequireVideo' {
    $plan = Get-Plan (New-BuildTree '1' '1' -WithDll) -Allow
    Assert-True ($plan.Mode -eq 'required') "mode $($plan.Mode)"
}

function New-FinishedPackage([string[]] $Files, [string] $Roots) {
    $script:caseNumber++
    $package = Join-Path $work "finished-$($script:caseNumber)"
    New-Item -ItemType Directory -Path $package | Out-Null
    foreach ($file in $Files) {
        if ($file -eq 'libmpv-2.dll') { Copy-Item -LiteralPath $fakeDll -Destination (Join-Path $package $file) }
        else { Set-Content -LiteralPath (Join-Path $package $file) -Value 'x' }
    }
    Set-Content -LiteralPath (Join-Path $package 'RUNTIME-DLLS.txt') -Value @('header', "Roots: $Roots")
    return $package
}
$requiredPlan = Get-Plan (New-BuildTree '1' '1' -WithDll) -Allow
$allFiles = @('libmpv-2.dll', 'Qt6OpenGL.dll', 'Qt6OpenGLWidgets.dll')
Test-Case 'a complete video package passes validation' {
    Assert-KetupaViewVideoPackage -PackageDirectory (New-FinishedPackage $allFiles 'ketupaview.exe, libmpv-2.dll') -Plan $requiredPlan
}
Test-Case 'a video package without libmpv-2.dll fails validation' {
    Assert-KetupaViewVideoPackage -PackageDirectory (New-FinishedPackage @('Qt6OpenGL.dll', 'Qt6OpenGLWidgets.dll') 'ketupaview.exe, libmpv-2.dll') -Plan $requiredPlan
} 'missing required runtime file: libmpv-2.dll'
Test-Case 'a video package without Qt OpenGL widgets fails validation' {
    Assert-KetupaViewVideoPackage -PackageDirectory (New-FinishedPackage @('libmpv-2.dll', 'Qt6OpenGL.dll') 'ketupaview.exe, libmpv-2.dll') -Plan $requiredPlan
} 'missing required runtime file: Qt6OpenGLWidgets.dll'
Test-Case 'a video package whose inventory lacks the libmpv root fails validation' {
    Assert-KetupaViewVideoPackage -PackageDirectory (New-FinishedPackage $allFiles 'ketupaview.exe') -Plan $requiredPlan
} 'does not list libmpv-2.dll'
Test-Case 'an image-only package must not ship libmpv-2.dll' {
    $plan = Get-Plan (New-BuildTree '0' '0')
    Assert-KetupaViewVideoPackage -PackageDirectory (New-FinishedPackage $allFiles 'ketupaview.exe') -Plan $plan
} 'must not contain libmpv-2.dll'

if ($script:failures -gt 0) {
    Write-Host "$($script:failures) Windows video packaging test(s) failed"
    exit 1
}
Write-Host 'All Windows video packaging tests passed'
