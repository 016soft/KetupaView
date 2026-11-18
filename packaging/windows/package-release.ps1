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
    # Video playback is Qt Multimedia (FFmpeg backend), deployed by windeployqt
    # when the build links it. -RequireVideo refuses a build without it.
    [switch] $RequireVideo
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
# windeployqt stages Qt6Multimedia.dll, the multimedia plugins and Qt's FFmpeg
# DLLs only when ketupaview.exe links Qt Multimedia.
$videoEnabled = (Test-Path (Join-Path $deploymentDirectory 'Qt6Multimedia.dll')) -or
    (Test-Path (Join-Path $BuildDirectory 'Qt6Multimedia.dll'))
if ($RequireVideo -and !$videoEnabled) {
    throw '-RequireVideo: Qt6Multimedia.dll was not deployed; configure with KETUPAVIEW_ENABLE_VIDEO=ON.'
}
Write-Host "Video playback in this package: $(if ($videoEnabled) { 'Qt Multimedia' } else { 'not included' })"
$excludedDlls = @('libwebpmux.dll', 'dxcompiler.dll', 'dxil.dll')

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
@('iconengines', 'imageformats', 'multimedia', 'platforms', 'styles', 'tls') |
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

# The updater's HTTPS uses Windows' own TLS (Schannel). Qt's OpenSSL backend
# would need libssl, which is not shipped, and the certificate-only backend
# cannot connect; keep exactly the Schannel plugin.
$packagedTls = Join-Path $OutputDirectory 'tls'
if (!(Test-Path (Join-Path $packagedTls 'qschannelbackend.dll'))) {
    throw "Qt's Schannel TLS plugin was not staged: $packagedTls\qschannelbackend.dll"
}
Get-ChildItem $packagedTls -File |
    Where-Object { $_.Name -ne 'qschannelbackend.dll' } |
    Remove-Item -Force

$pruneArguments = @{ PackageDirectory = $OutputDirectory }
if ($videoEnabled) {
    # The video module is loaded at run time (src/video/video_module_loader.h),
    # so no PE import names it; keep it and Qt Multimedia/FFmpeg it imports.
    $pruneArguments.DynamicRootDlls = @('ketupaview_video.dll')
}
& (Join-Path $PSScriptRoot 'prune-runtime.ps1') @pruneArguments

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

# Licence notices: KetupaView's own LICENSE and NOTICE, and ONE generated
# THIRD-PARTY-NOTICES.txt covering every shipped DLL (component list, then
# each licence text once). Policy: AGENTS.md in KetupaView-CI and
# packaging/third-party/README.md. The generator fails on an unattributed DLL
# or a licence without text, so run it after pruning, on the final DLL set.
Copy-Item (Join-Path $projectRoot 'LICENSE') (Join-Path $OutputDirectory 'LICENSE.txt')
Copy-Item (Join-Path $projectRoot 'NOTICE') (Join-Path $OutputDirectory 'NOTICE.txt')
$python = $null
$pythonArguments = @()
foreach ($candidate in @(@{ Exe = 'py.exe'; Args = @('-3') }, @{ Exe = 'python.exe'; Args = @() })) {
    $command = Get-Command $candidate.Exe -ErrorAction SilentlyContinue
    if (!$command) { continue }
    $probe = @($candidate.Args) + @('-c', 'import sys; sys.exit(sys.version_info < (3, 9))')
    # A missing py -3 version or the Microsoft Store python.exe stub writes to
    # stderr, which Windows PowerShell turns into a terminating error here.
    try { & $command.Source @probe 2>$null } catch { continue }
    if ($LASTEXITCODE -eq 0) {
        $python = $command.Source
        $pythonArguments = @($candidate.Args)
        break
    }
}
if (!$python) { throw 'Python 3.9+ (py.exe or python.exe) is required to generate THIRD-PARTY-NOTICES.txt.' }
$thirdParty = Join-Path $projectRoot 'packaging\third-party'
$noticeArguments = @(
    (Join-Path $thirdParty 'generate-notices.py'),
    '--manifest', (Join-Path $thirdParty 'components.json'),
    '--package-dir', $OutputDirectory,
    '--qt-sbom-dir', (Join-Path $QtRoot 'sbom'),
    '--vcpkg-share', (Join-Path $VcpkgInstalled 'share'),
    '--kde-licenses', (Join-Path $BuildDirectory 'kimageformats-licenses'),
    '--license-texts', (Join-Path $thirdParty 'licenses'),
    '--license-texts', (Join-Path $projectRoot 'packaging\licenses'),
    '--existing-license', 'GPL-3.0-only=LICENSE.txt',
    '--output', (Join-Path $OutputDirectory 'THIRD-PARTY-NOTICES.txt')
)
$noticeCommand = $pythonArguments + $noticeArguments
& $python @noticeCommand
if ($LASTEXITCODE -ne 0) { throw 'Generating THIRD-PARTY-NOTICES.txt failed; see the error above.' }

$videoBuildInfo = @(if ($videoEnabled) {
        'Video: Qt Multimedia 6.12.0, FFmpeg backend with the FFmpeg DLLs shipped by Qt (LGPL build)'
    } else {
        'Video: not included (KETUPAVIEW_ENABLE_VIDEO=OFF)'
    })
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
) + $videoBuildInfo | Set-Content -Encoding UTF8 (Join-Path $OutputDirectory 'BUILD-INFO.txt')

$readme = Join-Path $PSScriptRoot 'README.txt'
Copy-Item $readme $OutputDirectory

$requiredFiles = @(
    'ketupaview-version.json', 'LICENSE.txt', 'NOTICE.txt', 'THIRD-PARTY-NOTICES.txt', 'BUILD-INFO.txt',
    'ketupaview.exe', 'vc_redist.x64.exe', 'Qt6Core.dll', 'Qt6Gui.dll', 'Qt6Widgets.dll',
    'archive.dll', 'zip.dll', 'KF6Archive.dll', 'openjp2.dll', 'raw.dll', 'heif.dll', 'libde265.dll',
    'platforms/qwindows.dll', 'imageformats/qjpeg.dll', 'imageformats/qgif.dll',
    'imageformats/qtiff.dll', 'imageformats/kimg_ani.dll', 'imageformats/kimg_jp2.dll',
    'imageformats/kimg_kra.dll', 'imageformats/kimg_raw.dll', 'imageformats/kimg_tga.dll',
    'imageformats/kimg_heif.dll'
)
if ($videoEnabled) {
    $requiredFiles += @('ketupaview_video.dll', 'Qt6Multimedia.dll', 'multimedia/ffmpegmediaplugin.dll')
}
foreach ($relative in $requiredFiles) {
    if (!(Test-Path (Join-Path $OutputDirectory $relative))) {
        throw "Package is missing required runtime file: $relative"
    }
}
if (Test-Path (Join-Path $OutputDirectory 'licenses')) {
    throw 'The per-component licenses folder was replaced by THIRD-PARTY-NOTICES.txt; do not ship it.'
}

if ($videoEnabled) {
    # The FFmpeg plugin's imports (avcodec, avformat, ...) must have survived pruning.
    $dumpbin = (Get-Command dumpbin.exe -ErrorAction Stop).Source
    $pluginImports = & $dumpbin /DEPENDENTS (Join-Path $OutputDirectory 'multimedia\ffmpegmediaplugin.dll') | Out-String
    foreach ($match in [regex]::Matches($pluginImports, '(?im)^\s*((?:av|sw)[a-z]+-\d+\.dll)\s*$')) {
        if (!(Test-Path (Join-Path $OutputDirectory $match.Groups[1].Value))) {
            throw "Package is missing FFmpeg runtime file: $($match.Groups[1].Value)"
        }
    }
}

Write-Host "Created self-contained KetupaView Release directory: $OutputDirectory"
