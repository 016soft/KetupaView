# Windows guest entry point, uploaded and invoked by scripts/vm/linux/run.sh.
# PowerShell 5.1; source is mirrored separately from persistent build trees.
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)]
    [ValidateSet('Sync','Build','Test','StartGui','GuiStatus')]
    [string]$Action,
    [Parameter(Mandatory=$true)]
    [ValidatePattern('^[a-zA-Z0-9_-]{1,80}$')]
    [string]$RunId,
    [ValidateSet('windows-debug','windows-release')]
    [string]$Preset = 'windows-debug',
    [ValidateRange(1,64)]
    [int]$Jobs = 4,
    [string]$Filter = ''
)
$ErrorActionPreference = 'Stop'
$root = Join-Path $env:USERPROFILE 'KetupaViewVM'
$source = Join-Path $root 'source'
$build = Join-Path (Join-Path $root 'build') $Preset
$tools = Join-Path $root 'tools'
$reports = Join-Path $root 'reports'
$taskName = 'KetupaViewVmGuiTests'
$guiRequest = Join-Path $root 'gui-request.json'

function Assert-Exit([string]$What) {
    if ($LASTEXITCODE -ne 0) { throw "$What failed (exit code $LASTEXITCODE)" }
}

function Import-MsvcEnvironment {
    $vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $vswhere)) { throw "vswhere.exe missing: $vswhere" }
    $vs = (& $vswhere -latest -version '[17.0,18.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1)
    if (-not $vs) { throw 'MSVC 2022 x64 workload not found; run bootstrap-windows-vm.ps1 in the Windows guest.' }
    $devcmd = Join-Path $vs 'Common7\Tools\VsDevCmd.bat'
    if (-not (Test-Path $devcmd)) { throw "Missing $devcmd" }
    $lines = & cmd.exe /d /s /c ('call "' + $devcmd + '" -no_logo -arch=amd64 -host_arch=amd64 >nul && set')
    Assert-Exit 'VsDevCmd'
    foreach ($line in $lines) {
        if ($line -match '^([^=]+)=(.*)$') {
            [Environment]::SetEnvironmentVariable($matches[1], $matches[2], 'Process')
        }
    }
    $qt = [Environment]::GetEnvironmentVariable('QT_MSVC_ROOT', 'User')
    $vcpkg = [Environment]::GetEnvironmentVariable('VCPKG_ROOT', 'User')
    if (-not $qt -or -not (Test-Path (Join-Path $qt 'bin\windeployqt.exe'))) {
        throw 'QT_MSVC_ROOT must be a Qt 6.12 msvc2022_64 kit with windeployqt; run bootstrap-windows-vm.ps1.'
    }
    if (-not $vcpkg -or -not (Test-Path (Join-Path $vcpkg 'scripts\buildsystems\vcpkg.cmake'))) {
        throw 'VCPKG_ROOT must point to a populated vcpkg checkout; run setup-windows-vm.ps1.'
    }
    $env:QT_MSVC_ROOT = $qt
    $env:VCPKG_ROOT = $vcpkg
    $env:PATH = (Join-Path $qt 'bin') + ';' + $env:PATH
}

function Invoke-Build {
    if (-not (Test-Path (Join-Path $source 'CMakePresets.json'))) {
        throw "No synced KetupaView sources at $source"
    }
    Import-MsvcEnvironment
    New-Item -ItemType Directory -Path $build -Force | Out-Null
    Write-Host "Configuring $Preset in $build"
    & cmake.exe --preset $Preset -S $source -B $build
    Assert-Exit 'CMake configure'
    & cmake.exe --build $build --parallel $Jobs
    Assert-Exit 'CMake build'
}

function Invoke-Tests {
    if (-not (Test-Path (Join-Path $build 'CTestTestfile.cmake'))) {
        throw "No configured build at $build; run build first."
    }
    Import-MsvcEnvironment
    New-Item -ItemType Directory -Path $reports -Force | Out-Null
    $junit = Join-Path $env:USERPROFILE ("kv-vm-junit-$RunId.xml")
    $args = @('--test-dir', $build, '--output-on-failure', '--output-junit', $junit)
    if ($Filter) { $args += @('-R', $Filter) }
    Write-Host "Running Windows CTest ($Preset) on the VM"
    & ctest.exe @args
    Assert-Exit 'CTest'
}

function Invoke-Sync {
    $archive = Join-Path $env:USERPROFILE ("kv-vm-source-$RunId.tar")
    $stage = Join-Path $root ("staging-$RunId")
    $marker = Join-Path $root '.source-mirror-owned-by-kv-vm'
    if (-not (Test-Path $archive)) { throw "Source archive not uploaded: $archive" }
    if ((Test-Path $source) -and -not (Test-Path $marker)) {
        throw "Refusing to mirror into existing, unmanaged directory: $source"
    }
    New-Item -ItemType Directory -Path $root,$tools,$reports,$stage -Force | Out-Null
    try {
        & tar.exe -xf $archive -C $stage
        Assert-Exit 'Source archive extraction'
        if (-not (Test-Path (Join-Path $stage 'CMakeLists.txt'))) {
            throw 'Archive does not contain KetupaView CMakeLists.txt.'
        }
        if (-not (Test-Path $source)) {
            New-Item -ItemType Directory -Path $source -Force | Out-Null
            Set-Content -LiteralPath $marker -Value 'Dedicated disposable source mirror. Build output lives in ../build.' -Encoding ASCII
        }
        # /MIR reconciles deletions ONLY in the guarded source mirror.
        & robocopy.exe $stage $source /MIR /R:1 /W:1 /NFL /NDL /NJH /NJS /NP
        if ($LASTEXITCODE -ge 8) { throw "robocopy failed ($LASTEXITCODE)" }
        $uploadedInvoke = Join-Path $env:USERPROFILE ("kv-vm-invoke-$RunId.ps1")
        $uploadedWorker = Join-Path $env:USERPROFILE ("kv-vm-worker-$RunId.ps1")
        if (-not (Test-Path $uploadedInvoke) -or -not (Test-Path $uploadedWorker)) {
            throw 'Expected uploaded guest helper scripts are missing.'
        }
        Copy-Item -LiteralPath $uploadedInvoke -Destination (Join-Path $tools 'invoke.ps1') -Force
        Copy-Item -LiteralPath $uploadedWorker -Destination (Join-Path $tools 'gui-worker.ps1') -Force
        Write-Host "Source mirror updated: $source"
    }
    finally {
        Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
        Remove-Item -LiteralPath $archive -Force -ErrorAction SilentlyContinue
    }
}

function Start-GuiTests {
    $null = Get-ScheduledTask -TaskName $taskName -ErrorAction Stop
    if (-not (Test-Path (Join-Path $tools 'gui-worker.ps1'))) {
        throw 'GUI worker is missing; synchronize from Linux first.'
    }
    if (Test-Path $guiRequest) {
        $prior = Get-Content -Raw $guiRequest | ConvertFrom-Json
        $priorStatus = Join-Path $reports ("gui-$($prior.run_id).json")
        if (Test-Path $priorStatus) {
            $state = (Get-Content -Raw $priorStatus | ConvertFrom-Json).state
            if ($state -in @('queued','running')) {
                throw "A GUI test job is already active: $($prior.run_id)"
            }
        }
    }
    New-Item -ItemType Directory -Path $reports -Force | Out-Null
    $status = Join-Path $reports ("gui-$RunId.json")
    @{run_id=$RunId; state='queued'; exit_code=$null} |
        ConvertTo-Json -Compress | Set-Content -Path $status -Encoding UTF8
    @{run_id=$RunId; preset=$Preset; filter=$Filter} |
        ConvertTo-Json -Compress | Set-Content -Path $guiRequest -Encoding UTF8
    Start-ScheduledTask -TaskName $taskName
    Write-Host "Started GUI tests for $RunId. A logged-in Windows desktop is required."
}

function Show-GuiStatus {
    $status = Join-Path $reports ("gui-$RunId.json")
    if (-not (Test-Path $status)) { throw "No GUI status found for $RunId" }
    $result = Get-Content -Raw $status | ConvertFrom-Json
    Write-Host "GUI tests: $($result.state) ($RunId)"
    switch ($result.state) {
        'queued' { exit 3 }
        'running' { exit 3 }
        'finished' { exit ([int]$result.exit_code) }
        default { throw "Unexpected GUI status: $($result.state)" }
    }
}

try {
    switch ($Action) {
        Sync { Invoke-Sync }
        Build { Invoke-Build }
        Test { Invoke-Tests }
        StartGui { Start-GuiTests }
        GuiStatus { Show-GuiStatus }
    }
    exit 0
}
catch {
    Write-Error $_
    exit 1
}
