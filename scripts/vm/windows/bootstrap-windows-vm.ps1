# KetupaView Windows 11 VM development bootstrap.
# Standalone: copy this one file into the VM. No private repository access needed.
# Installs native MSVC 2022 + CMake/Ninja/Python + Qt 6.12 + vcpkg + OpenSSH.
# Requires Windows PowerShell 5.1, administrator elevation, internet and winget.
# Re-run after a reboot if a Windows installer reports a pending restart.
[CmdletBinding()]
param(
    [string]$QtVersion = '6.12.0',
    [string]$SdkRoot = (Join-Path $env:USERPROFILE 'KetupaViewSDK'),
    [string]$VcpkgCommit = '3cd21e48a75f67acfef289da52893ce79144aaa1',
    [switch]$SkipOpenSSH,
    [switch]$CheckOnly
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Write-Step([string]$Message) {
    Write-Host ""
    Write-Host "==> $Message" -ForegroundColor Cyan
}
function Assert-External([string]$What, [int[]]$Allowed = @(0)) {
    if ($LASTEXITCODE -notin $Allowed) { throw "$What failed (exit code $LASTEXITCODE)" }
    if ($LASTEXITCODE -eq 3010) { Write-Warning "$What requests a Windows restart before using the toolchain." }
}
function Refresh-Path {
    $machine = [Environment]::GetEnvironmentVariable('Path', 'Machine')
    $user = [Environment]::GetEnvironmentVariable('Path', 'User')
    $env:Path = "$machine;$user"
}
function Find-Command([string]$Name) {
    $command = Get-Command $Name -ErrorAction SilentlyContinue
    if ($null -eq $command) { return $null }
    return $command.Source
}
function Require-Administrator {
    $principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
    if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        throw 'Run PowerShell as Administrator (preferably UAC elevation of the same user that will run the Windows SSH builds).'
    }
}
# Native installer stdout must go to the host, not the PowerShell success
# pipeline: Ensure-Python/Ensure-Qt/Ensure-Vcpkg return a single path.
function Invoke-WinGetInstall([string]$Id, [string]$Override = '') {
    Write-Step "Installing $Id via Windows Package Manager"
    $arguments = @('install','--exact','--id',$Id,'--source','winget',
                   '--accept-source-agreements','--accept-package-agreements',
                   '--disable-interactivity','--silent')
    if ($Override) { $arguments += @('--override',$Override) }
    & winget.exe @arguments | Out-Host
    Assert-External "winget install $Id" @(0,3010)
    Refresh-Path
}
function Assert-CMakeVersion {
    $exe = Find-Command 'cmake.exe'
    if (-not $exe) { return $false }
    $first = (& $exe --version | Select-Object -First 1)
    if ($first -notmatch 'cmake version (\d+)\.(\d+)') { return $false }
    $major = [int]$matches[1]
    $minor = [int]$matches[2]
    return ($major -gt 3 -or ($major -eq 3 -and $minor -ge 30))
}
function Get-VsWhere {
    return (Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe')
}
function Get-Msvc2022Install([bool]$RequireCpp = $true) {
    $vswhere = Get-VsWhere
    if (-not (Test-Path $vswhere)) { return $null }
    $args = @('-latest','-version','[17.0,18.0)','-products','*')
    if ($RequireCpp) { $args += @('-requires','Microsoft.VisualStudio.Component.VC.Tools.x86.x64') }
    $args += @('-property','installationPath')
    $matches = & $vswhere @args
    if ($LASTEXITCODE -ne 0) { throw 'vswhere failed' }
    $candidate = $matches | Select-Object -First 1
    if (-not $candidate) { return $null }
    return [string]$candidate
}
function Ensure-Msvc {
    Write-Step 'Checking Visual Studio 2022 C++ build tools'
    if (Get-Msvc2022Install) { Write-Host 'MSVC 2022 C++ workload already installed.'; return }
    $any2022 = Get-Msvc2022Install $false
    $vsArguments = '--passive --wait --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended'
    if ($any2022) {
        # Repair a partial VS 2022 installation rather than reporting success.
        $setup = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\setup.exe'
        if (-not (Test-Path $setup)) { throw "Visual Studio Installer is missing: $setup" }
        Write-Step 'Adding C++ workload to existing Visual Studio 2022 instance'
        & $setup modify --installPath $any2022 --passive --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended | Out-Host
        Assert-External 'Visual Studio C++ workload modify' @(0,3010)
    } else {
        Invoke-WinGetInstall 'Microsoft.VisualStudio.2022.BuildTools' $vsArguments
    }
    if (-not (Get-Msvc2022Install)) {
        throw 'Visual Studio 2022 C++ workload is not yet usable. Restart Windows if requested, then rerun the script.'
    }
}
function Ensure-Tool([string]$Id,[string]$Command) {
    if (Find-Command $Command) { Write-Host "$Command present"; return }
    Invoke-WinGetInstall $Id
    if (-not (Find-Command $Command)) { throw "$Command is not available after installing $Id. Open a new Administrator PowerShell and rerun." }
}
function Find-Python313 {
    $launcher = Find-Command 'py.exe'
    if ($launcher) {
        try {
            $path = & $launcher -3.13 -c 'import sys; print(sys.executable)' 2>$null
            if ($LASTEXITCODE -eq 0 -and $path -and (Test-Path $path)) { return [string]$path }
        } catch {
            # The launcher may exist without Python 3.13. Install it below.
        }
    }
    foreach ($path in @(
        (Join-Path $env:LOCALAPPDATA 'Programs\Python\Python313\python.exe'),
        (Join-Path $env:ProgramFiles 'Python313\python.exe'),
        (Join-Path $env:ProgramFiles 'Python313\python3.exe')
    )) {
        if (Test-Path $path) { return $path }
    }
    return $null
}
function Ensure-Python {
    $python = Find-Python313
    if (-not $python) {
        Invoke-WinGetInstall 'Python.Python.3.13'
        $python = Find-Python313
    }
    if (-not $python) { throw 'Python 3.13 could not be located. Restart PowerShell and rerun.' }
    Write-Host "Using Python: $python"
    return $python
}
# Files a usable kit must contain. Qt Multimedia (video playback) brings its
# FFmpeg media plugin; Qt ships the FFmpeg DLLs it needs with the module.
$QtKitRequiredFiles = @(
    'bin\windeployqt.exe',
    'bin\lrelease.exe',
    'plugins\imageformats\qtiff.dll',
    'plugins\imageformats\qtiffd.dll',
    'lib\cmake\Qt6\Qt6Config.cmake',
    'lib\cmake\Qt6Multimedia\Qt6MultimediaConfig.cmake',
    'plugins\multimedia\ffmpegmediaplugin.dll',
    'translations\qtbase_hu.qm'
)
function Test-QtKit([string]$Root) {
    foreach ($relative in $QtKitRequiredFiles) {
        if (-not (Test-Path (Join-Path $Root $relative))) { return $false }
    }
    return $true
}
function Ensure-Qt([string]$Python, [string]$Sdk) {
    $qtInstallBase = Join-Path $Sdk 'Qt'
    $qtRoot = Join-Path $qtInstallBase (Join-Path $QtVersion 'msvc2022_64')
    if (Test-QtKit $qtRoot) { Write-Host "Complete Qt kit already present: $qtRoot"; return $qtRoot }
    Write-Step "Installing Qt $QtVersion MSVC 2022 SDK with image formats and multimedia"
    # aqtinstall downloads from public Qt repositories over HTTPS.
    $venv = Join-Path $Sdk 'aqt-venv'
    $venvPython = Join-Path $venv 'Scripts\python.exe'
    if (-not (Test-Path $venvPython)) {
        & $Python -m venv $venv | Out-Host
        Assert-External 'Creating aqtinstall Python venv'
    }
    # Qt 6.11+ Windows packages use per-architecture metadata directories.
    # PyPI aqtinstall 3.3.0 still probes the obsolete directory layout and
    # fails with 'Failed to locate XML data'. Upstream PR #1000 fixes this,
    # but the correction is not yet present in a published release.
    # Pin a known upstream revision, rather than using a moving branch tip.
    $aqtSource = 'aqtinstall @ git+https://github.com/miurahr/aqtinstall.git@076e1659807d0b362a3ed684d54c2e9c775eb9c7'
    & $venvPython -m pip install --disable-pip-version-check --upgrade $aqtSource | Out-Host
    Assert-External 'Installing Qt 6.11+ capable aqtinstall from pinned upstream commit'
    Write-Host 'Checking that the selected Qt 6.12 Windows/MSVC kit is published...'
    $qtArchitectures = & $venvPython -m aqt list-qt windows desktop --arch $QtVersion
    Assert-External 'Listing Qt Windows architectures'
    if (([string]::Join(' ', [string[]]$qtArchitectures)) -notmatch '(^|\s)win64_msvc2022_64(\s|$)') {
        throw "Qt $QtVersion does not advertise the win64_msvc2022_64 kit: $qtArchitectures"
    }
    # Qt Tools and Qt Translations come with the normal base SDK archives;
    # qtimageformats (TIFF) and qtmultimedia (video playback) are the extra
    # modules required by KetupaView. Rerunning over an existing kit that
    # lacks a module adds it; aqtinstall rewrites the base archives in place.
    & $venvPython -m aqt install-qt windows desktop $QtVersion win64_msvc2022_64 -O $qtInstallBase -m qtimageformats qtmultimedia | Out-Host
    Assert-External 'Downloading Qt Windows SDK'
    if (-not (Test-QtKit $qtRoot)) {
        $missing = $QtKitRequiredFiles | Where-Object { -not (Test-Path (Join-Path $qtRoot $_)) }
        throw "Qt installation is incomplete (missing: $($missing -join ', ')). Check the Qt archives / imageformats and multimedia modules; do not build yet."
    }
    return $qtRoot
}
function Ensure-Vcpkg([string]$Sdk) {
    $vcpkgRoot = Join-Path $Sdk 'vcpkg'
    if (-not (Test-Path (Join-Path $vcpkgRoot '.git'))) {
        if (Test-Path $vcpkgRoot) { throw "Refusing to overwrite an existing non-Git directory: $vcpkgRoot" }
        Write-Step 'Cloning public Microsoft vcpkg over HTTPS (no GitHub login required)'
        $env:GIT_TERMINAL_PROMPT='0'
        & git.exe clone https://github.com/microsoft/vcpkg.git $vcpkgRoot | Out-Host
        Assert-External 'Cloning vcpkg'
    }
    $current = (& git.exe -C $vcpkgRoot rev-parse HEAD).Trim()
    Assert-External 'Inspecting vcpkg checkout'
    if ($current -ne $VcpkgCommit) {
        Write-Step 'Selecting the vcpkg baseline pinned by KetupaView vcpkg.json'
        # Do not destroy local changes in an existing checkout.
        & git.exe -C $vcpkgRoot diff --quiet
        if ($LASTEXITCODE -ne 0) { throw 'vcpkg checkout contains modified files; refusing to reset it.' }
        & git.exe -C $vcpkgRoot checkout --detach $VcpkgCommit | Out-Host
        Assert-External 'Checking out vcpkg pinned commit'
    }
    $vcpkgExe = Join-Path $vcpkgRoot 'vcpkg.exe'
    if (-not (Test-Path $vcpkgExe)) {
        Write-Step 'Bootstrapping vcpkg'
        & (Join-Path $vcpkgRoot 'bootstrap-vcpkg.bat') -disableMetrics | Out-Host
        Assert-External 'Bootstrapping vcpkg'
    }
    if (-not (Test-Path $vcpkgExe)) { throw 'vcpkg.exe was not created.' }
    return $vcpkgRoot
}
function Ensure-OpenSsh {
    if ($SkipOpenSSH) { Write-Host 'OpenSSH provisioning skipped by request.'; return }
    Write-Step 'Enabling Windows OpenSSH Server (no private keys are copied)'
    $cap = Get-WindowsCapability -Online -Name 'OpenSSH.Server~~~~0.0.1.0'
    if ($cap.State -ne 'Installed') {
        Add-WindowsCapability -Online -Name 'OpenSSH.Server~~~~0.0.1.0' | Out-Null
    }
    Set-Service -Name sshd -StartupType Automatic
    if ((Get-Service sshd).Status -ne 'Running') { Start-Service sshd }
    # Limit Windows' own default OpenSSH rule too, if the feature created one.
    if (Get-NetFirewallRule -Name 'OpenSSH-Server-In-TCP' -ErrorAction SilentlyContinue) {
        Set-NetFirewallRule -Name 'OpenSSH-Server-In-TCP' -RemoteAddress LocalSubnet -Enabled True
    }
    if (-not (Get-NetFirewallRule -Name 'KetupaView-VM-SSH-Private' -ErrorAction SilentlyContinue)) {
        # Restrict inbound SSH to the guest's directly connected subnet.
        New-NetFirewallRule -Name 'KetupaView-VM-SSH-Private' -DisplayName 'KetupaView VM SSH (local subnet)' -Direction Inbound -Protocol TCP -LocalPort 22 -Action Allow -RemoteAddress LocalSubnet | Out-Null
    }
    Write-Host 'sshd ready. For Linux automation, authorize a DEDICATED Linux VM public key later.'
}
function Assert-Ready([string]$QtRoot,[string]$VcpkgRoot) {
    Write-Step 'Final prerequisites check'
    $errors = New-Object System.Collections.Generic.List[string]
    if (-not (Assert-CMakeVersion)) { $errors.Add('CMake 3.30+ is missing') }
    if (-not (Find-Command 'ninja.exe')) { $errors.Add('Ninja is missing') }
    if (-not (Find-Command 'git.exe')) { $errors.Add('Git is missing') }
    if (-not (Get-Msvc2022Install)) { $errors.Add('Visual Studio 2022 MSVC x64 C++ workload is missing') }
    if (-not (Find-Python313)) { $errors.Add('Python 3.13 is missing') }
    if (-not (Test-QtKit $QtRoot)) { $errors.Add('Qt 6.12 MSVC kit is incomplete') }
    if (-not (Test-Path (Join-Path $VcpkgRoot 'vcpkg.exe'))) { $errors.Add('vcpkg.exe is missing') }
    if ($errors.Count -gt 0) { throw ('Bootstrap validation failed: ' + ($errors -join '; ')) }
    Write-Host 'PASS: MSVC, CMake, Ninja, Git, Python, Qt (including TIFF), and vcpkg.' -ForegroundColor Green
}

try {
    if ($QtVersion -notmatch '^6\.12\.\d+$') { throw 'Use a Qt 6.12.x version, e.g. 6.12.0, matching KetupaView.' }
    if (-not $CheckOnly) { Require-Administrator }
    Refresh-Path
    if (-not (Find-Command 'winget.exe') -and -not $CheckOnly) {
        throw 'winget is missing. Update/install Microsoft App Installer first, then rerun this script.'
    }
    $qtRoot = Join-Path (Join-Path $SdkRoot 'Qt') (Join-Path $QtVersion 'msvc2022_64')
    $vcpkgRoot = Join-Path $SdkRoot 'vcpkg'
    if (-not $CheckOnly) {
        New-Item -ItemType Directory -Force -Path $SdkRoot | Out-Null
        Write-Step 'Installing basic native Windows tools'
        Ensure-Tool 'Git.Git' 'git.exe'
        if (-not (Assert-CMakeVersion)) { Invoke-WinGetInstall 'Kitware.CMake' }
        Ensure-Tool 'Ninja-build.Ninja' 'ninja.exe'
        $python = Ensure-Python
        Ensure-Msvc
        $qtRoot = Ensure-Qt $python $SdkRoot
        $vcpkgRoot = Ensure-Vcpkg $SdkRoot
        [Environment]::SetEnvironmentVariable('QT_MSVC_ROOT',$qtRoot,'User')
        [Environment]::SetEnvironmentVariable('VCPKG_ROOT',$vcpkgRoot,'User')
        # Also store for the same user in the current shell for immediate checks.
        $env:QT_MSVC_ROOT = $qtRoot
        $env:VCPKG_ROOT = $vcpkgRoot
        New-Item -ItemType Directory -Force -Path (Join-Path $env:USERPROFILE 'KetupaViewVM') | Out-Null
        Ensure-OpenSsh
        Refresh-Path
    }
    Assert-Ready $qtRoot $vcpkgRoot
    Write-Host "Qt: $qtRoot"
    Write-Host "vcpkg: $vcpkgRoot"
    Write-Host 'This VM does NOT require your private GitHub SSH key or a private repository clone.'
    Write-Host 'Next: set up a separate host-to-VM SSH public key and synchronize sources from Arch.'
    Write-Host 'Reboot Windows before the first full build, and run -CheckOnly to verify.'
} catch {
    Write-Error $_
    exit 1
}
