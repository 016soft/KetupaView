param(
    [Parameter(Mandatory = $true)]
    [string] $BuildDirectory,
    [Parameter(Mandatory = $true)]
    [string] $OutputDirectory,
    [Parameter(Mandatory = $true)]
    [string] $QtRoot,
    [Parameter(Mandatory = $true)]
    [string] $VcpkgInstalled,
    [string] $Configuration = 'Release',
    # Video playback (see video-runtime.ps1 and packaging/README.md). A build
    # configured with KETUPAVIEW_REQUIRE_MPV=ON is always packaged with video;
    # -RequireVideo additionally refuses a build that is not.
    [switch] $RequireVideo,
    [switch] $AllowUnpinnedVideoRuntime,
    [switch] $AllowVulkanLoaderImport,
    [string] $VideoRuntimeNotices,
    [string] $VideoSelfCheckFile,
    [switch] $SkipVideoSelfCheck
)

$ErrorActionPreference = 'Stop'
$BuildDirectory = (Resolve-Path $BuildDirectory).Path
$QtRoot = (Resolve-Path $QtRoot).Path
$VcpkgInstalled = (Resolve-Path $VcpkgInstalled).Path
$OutputDirectory = [System.IO.Path]::GetFullPath($OutputDirectory)

if (Test-Path $OutputDirectory) {
    throw "Refusing to overwrite existing package directory: $OutputDirectory"
}
$app = Join-Path (Join-Path $BuildDirectory $Configuration) 'ketupaview.exe'
if (!(Test-Path $app)) {
    $app = Join-Path $BuildDirectory 'ketupaview.exe'
}
if (!(Test-Path $app)) {
    throw "Release executable not found: $app"
}
. (Join-Path $PSScriptRoot 'version-metadata.ps1')
$versionMetadataPath = Join-Path $BuildDirectory 'ketupaview-version.json'
$versionMetadata = Read-KetupaViewVersionMetadata -MetadataFile $versionMetadataPath -Executable $app
$deploymentDirectory = Split-Path -Parent $app
if (!(Test-Path (Join-Path $deploymentDirectory 'archive.dll')) -and
    !(Test-Path (Join-Path $BuildDirectory 'archive.dll'))) {
    throw 'libarchive runtime was not deployed beside ketupaview.exe; refusing to package a stub/incomplete build.'
}

$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
. (Join-Path $PSScriptRoot 'video-runtime.ps1')
$videoPlan = Get-KetupaViewVideoPackagePlan -BuildDirectory $BuildDirectory `
    -DeploymentDirectory $deploymentDirectory `
    -LockFile (Join-Path $projectRoot 'packaging\video-runtime.lock') `
    -RequireVideo:$RequireVideo -AllowUnpinnedVideoRuntime:$AllowUnpinnedVideoRuntime `
    -AllowVulkanLoaderImport:$AllowVulkanLoaderImport
Assert-KetupaViewVideoPackageOptions -Plan $videoPlan -SkipVideoSelfCheck:$SkipVideoSelfCheck `
    -NoticeDirectory $VideoRuntimeNotices
Write-Host "Video playback in this package: $($videoPlan.Mode)"
$excludedDlls = @('libwebpmux.dll', 'dxcompiler.dll', 'dxil.dll')
if ($videoPlan.Mode -ne 'required') {
    # A stale copy from an earlier video build must not reach an image-only package.
    $excludedDlls += $videoPlan.DllName
}
if (!$VideoSelfCheckFile) {
    $VideoSelfCheckFile = Join-Path $projectRoot 'tests\fixtures\video_clip.mp4'
}

New-Item -ItemType Directory -Path $OutputDirectory | Out-Null
Copy-Item $app $OutputDirectory
Copy-Item -LiteralPath $versionMetadataPath -Destination $OutputDirectory

# windeployqt populated this fresh build tree with Qt runtime and plugin files.
@($deploymentDirectory, $BuildDirectory) | Select-Object -Unique | ForEach-Object {
    Get-ChildItem $_ -File -Filter '*.dll' -ErrorAction SilentlyContinue
} |
    Where-Object {
        $_.Name -notin $excludedDlls -and
        !($Configuration -eq 'Release' -and $_.Name -match 'd\.dll$')
    } |
    ForEach-Object {
        Copy-Item $_.FullName $OutputDirectory
    }
@('iconengines', 'imageformats', 'platforms', 'styles') |
    ForEach-Object {
        foreach ($baseDirectory in @($deploymentDirectory, $BuildDirectory) | Select-Object -Unique) {
            $source = Join-Path $baseDirectory $_
            if (Test-Path $source) {
                $destination = Join-Path $OutputDirectory $_
                New-Item -ItemType Directory -Path $destination -Force | Out-Null
                Get-ChildItem $source -Force |
                    Where-Object {
                        !($Configuration -eq 'Release' -and $_.Name -match 'd\.dll$')
                    } |
                    Copy-Item -Destination $destination -Recurse -Force
            }
        }
    }

# Stage vcpkg and KDE runtime DLLs used by archive, RAW, JP2 and HEIC
# image plugins. Exclude optional WebP muxing and the unneeded DXC runtime.
Get-ChildItem (Join-Path $VcpkgInstalled 'bin') -File -Filter '*.dll' |
    Where-Object { $_.Name -notin @('libwebpmux.dll', 'dxcompiler.dll', 'dxil.dll') } |
    ForEach-Object { Copy-Item $_.FullName $OutputDirectory -Force }
$kfRuntime = Join-Path $BuildDirectory 'kimageformats-prefix\bin'
if (Test-Path $kfRuntime) {
    Get-ChildItem $kfRuntime -File -Filter '*.dll' |
        Where-Object {
            !($Configuration -eq 'Release' -and $_.Name -match 'd\.dll$')
        } |
        ForEach-Object { Copy-Item $_.FullName $OutputDirectory -Force }
}
$packagedImageFormats = Join-Path $OutputDirectory 'imageformats'
if (!(Test-Path $packagedImageFormats)) {
    throw "KImageFormats plugins were not staged: $packagedImageFormats"
}
Remove-Item (Join-Path $packagedImageFormats 'qtga.dll') -Force -ErrorAction SilentlyContinue
Remove-Item (Join-Path $packagedImageFormats 'qtgad.dll') -Force -ErrorAction SilentlyContinue
Remove-Item (Join-Path $packagedImageFormats 'qwebp.dll') -Force -ErrorAction SilentlyContinue
Remove-Item (Join-Path $packagedImageFormats 'qwebpd.dll') -Force -ErrorAction SilentlyContinue

$pruneArguments = Get-KetupaViewVideoPruneArguments -Plan $videoPlan
$pruneArguments.PackageDirectory = $OutputDirectory
& (Join-Path $PSScriptRoot 'prune-runtime.ps1') @pruneArguments
Assert-KetupaViewVideoPackage -PackageDirectory $OutputDirectory -Plan $videoPlan

$redist = Join-Path $deploymentDirectory 'vc_redist.x64.exe'
if (!(Test-Path $redist)) {
    $redist = Join-Path $BuildDirectory 'vc_redist.x64.exe'
}
if (!(Test-Path $redist)) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path $vswhere) {
        $vsInstall = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        $redistRoot = Join-Path $vsInstall 'VC\Redist\MSVC'
        $redist = Get-ChildItem $redistRoot -Recurse -File -Filter 'vc_redist.x64.exe' -ErrorAction SilentlyContinue |
            Select-Object -First 1 -ExpandProperty FullName
    }
}
if (!$redist -or !(Test-Path $redist)) {
    throw 'The MSVC x64 redistributable was not found in the build tree or matching Visual Studio installation.'
}
Copy-Item $redist $OutputDirectory

$licenseDirectory = Join-Path $OutputDirectory 'licenses'
New-Item -ItemType Directory -Path $licenseDirectory | Out-Null
$qtLicenses = Join-Path $QtRoot 'Licenses'
if (Test-Path $qtLicenses) {
    Copy-Item $qtLicenses (Join-Path $licenseDirectory 'Qt') -Recurse
}
$qtSbom = Join-Path $QtRoot 'sbom'
if (Test-Path $qtSbom) {
    $qtLicenseInventory = Join-Path $licenseDirectory 'Qt-SBOM'
    New-Item -ItemType Directory -Path $qtLicenseInventory | Out-Null
    Get-ChildItem $qtSbom -File -Filter 'qtbase-*.spdx*' | Copy-Item -Destination $qtLicenseInventory
    Get-ChildItem $qtSbom -File -Filter 'qtsvg-*.spdx*' | Copy-Item -Destination $qtLicenseInventory
    Get-ChildItem $qtSbom -File -Filter 'qtimageformats-*.spdx*' | Copy-Item -Destination $qtLicenseInventory
    Get-ChildItem $qtSbom -File -Filter 'qttranslations-*.spdx*' | Copy-Item -Destination $qtLicenseInventory
}
$kimageformatsLicenses = Join-Path $BuildDirectory 'kimageformats-licenses'
if (Test-Path $kimageformatsLicenses) {
    $kimageformatsLicenseDestination = Join-Path $licenseDirectory 'KImageFormats'
    New-Item -ItemType Directory -Path $kimageformatsLicenseDestination -Force | Out-Null
    Get-ChildItem $kimageformatsLicenses -Force |
        Copy-Item -Destination $kimageformatsLicenseDestination -Recurse -Force
}
Copy-Item (Join-Path $projectRoot 'LICENSE') $licenseDirectory
Copy-Item (Join-Path $projectRoot 'NOTICE') $licenseDirectory
Copy-Item (Join-Path $projectRoot 'THIRD_PARTY.md') $licenseDirectory
foreach ($package in @('libarchive', 'libzip', 'zlib', 'bzip2', 'liblzma', 'lz4', 'zstd', 'libwebp', 'libraw', 'openjpeg', 'libheif', 'libde265')) {
    $source = Join-Path (Join-Path (Join-Path $VcpkgInstalled 'share') $package) 'copyright'
    if (Test-Path $source) {
        Copy-Item $source (Join-Path $licenseDirectory "$package-copyright.txt")
    }
}

$videoBuildInfo = @(Get-KetupaViewVideoBuildInfoLines -Plan $videoPlan)
$videoNotices = Copy-KetupaViewVideoNotices -Plan $videoPlan -LicenseDirectory $licenseDirectory `
    -NoticeDirectory $VideoRuntimeNotices
if ($videoNotices) { $videoBuildInfo += $videoNotices }
@(
    "Version: $($versionMetadata.version)",
    "Source commit: $($versionMetadata.source_commit)",
    "Source dirty: $($versionMetadata.source_dirty)",
    "Architecture: x64 / Visual Studio 2026 / $Configuration",
    'Qt: 6.12.0 msvc2022_64',
    'Qt Image Formats: 6.12.0 (TIFF plugin only; TGA/WebP use other handlers)',
    'KDE KImageFormats: 6.31.0 (HEIC/HEIF read support enabled)',
    'HEIC decoder: libheif 1.23.5 with libde265 1.1.3 (no x265 encoder)',
    'LibRaw: vcpkg 0.22.2, x64-windows',
    'OpenJPEG: vcpkg 2.5.4, x64-windows',
    'libarchive: vcpkg 3.8.9, x64-windows',
    'libzip: vcpkg 1.11.4, x64-windows',
    'libwebp: vcpkg 1.6.0, x64-windows',
    'vcpkg baseline: 3cd21e48a75f67acfef289da52893ce79144aaa1',
    'Archive features: ZIP/CBZ listing and indexed reads (libzip); 7z/RAR/CBR (libarchive)',
    'Image formats: Qt image plugins, KImageFormats, LibRaw, OpenJPEG, and WebP',
    "Packaged: $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss K')"
) + $videoBuildInfo | Set-Content -Encoding UTF8 (Join-Path $licenseDirectory 'BUILD-INFO.txt')

$readme = Join-Path $PSScriptRoot 'README.txt'
Copy-Item $readme $OutputDirectory

$requiredFiles = @(
    'ketupaview-version.json',
    'ketupaview.exe', 'vc_redist.x64.exe', 'Qt6Core.dll', 'Qt6Gui.dll', 'Qt6Widgets.dll',
    'archive.dll', 'zip.dll', 'KF6Archive.dll', 'openjp2.dll', 'raw.dll', 'heif.dll', 'libde265.dll',
    'platforms/qwindows.dll', 'imageformats/qjpeg.dll', 'imageformats/qgif.dll',
    'imageformats/qtiff.dll', 'imageformats/kimg_ani.dll', 'imageformats/kimg_jp2.dll',
    'imageformats/kimg_kra.dll', 'imageformats/kimg_raw.dll', 'imageformats/kimg_tga.dll',
    'imageformats/kimg_heif.dll'
)
foreach ($relative in $requiredFiles) {
    if (!(Test-Path (Join-Path $OutputDirectory $relative))) {
        throw "Package is missing required runtime file: $relative"
    }
}

if ($videoPlan.Mode -eq 'required') {
    # The finished package itself must decode a video with its own libmpv.
    $selfCheck = if ($SkipVideoSelfCheck) {
        'Packaged video self-check: NOT RUN (-SkipVideoSelfCheck)'
    } else {
        # Pinned release inputs must also be decoder-only builds.
        Invoke-KetupaViewVideoSelfCheck -PackageDirectory $OutputDirectory -VideoFile $VideoSelfCheckFile `
            -RequireDecoderOnly:$videoPlan.Pinned
    }
    Add-Content -LiteralPath (Join-Path $licenseDirectory 'BUILD-INFO.txt') -Value $selfCheck -Encoding UTF8
}

Write-Host "Created self-contained KetupaView Release directory: $OutputDirectory"
