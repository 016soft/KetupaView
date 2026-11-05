# Windows guest entry point, uploaded and invoked by scripts/vm/linux/run.sh.
# PowerShell 5.1; source is mirrored separately from persistent build trees.
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)]
    [ValidateSet('Sync','Build','Test','StartGui','GuiStatus','CheckAppStopped','StartApp')]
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
$appTaskName = 'KetupaViewVmRunApp'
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

function Assert-AppStopped {
    # Windows locks a running EXE; fail before attempting to relink it.
    $running = @(Get-Process -Name 'ketupaview' -ErrorAction SilentlyContinue)
    if ($running.Count -gt 0) {
        throw 'KetupaView is already running in Windows. Close it in the VM desktop before rebuilding or using --run.'
    }
}

function Start-App {
    $exe = Join-Path $build 'ketupaview.exe'
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) {
        throw "KetupaView executable not found: $exe (run --build-only first)."
    }
    Assert-AppStopped

    # An SSH session cannot display a GUI. Task Scheduler uses the logged-in
    # user's existing interactive token; the EXE is the task action itself so
    # its lifetime is not tied to a short-lived PowerShell worker process.
    $account = [Security.Principal.WindowsIdentity]::GetCurrent().Name
    $existing = Get-ScheduledTask -TaskName $appTaskName -ErrorAction SilentlyContinue
    if ($existing -and $existing.State -eq 'Running') {
        throw "Windows launch task $appTaskName is already running. Inspect Task Scheduler in the VM."
    }
    $action = New-ScheduledTaskAction -Execute $exe -WorkingDirectory $build
    $principal = New-ScheduledTaskPrincipal -UserId $account -LogonType Interactive -RunLevel Limited
    $settings = New-ScheduledTaskSettingsSet -ExecutionTimeLimit ([TimeSpan]::Zero) -MultipleInstances IgnoreNew

    try {
        Register-ScheduledTask -TaskName $appTaskName -Action $action -Principal $principal -Settings $settings -Force -ErrorAction Stop | Out-Null
        Start-ScheduledTask -TaskName $appTaskName -ErrorAction Stop
    } catch {
        throw "Cannot start an interactive KetupaView task for $account. Keep that account logged into the Windows desktop and check Task Scheduler permissions. Details: $_"
    }

    # Start-ScheduledTask only signals the scheduler: confirm the process
    # actually appeared, and fail if it exits immediately.
    for ($i = 0; $i -lt 30; $i++) {
        Start-Sleep -Milliseconds 500
        $running = @(Get-Process -Name 'ketupaview' -ErrorAction SilentlyContinue)
        foreach ($process in $running) {
            try {
                if ($process.Path -ieq $exe -and -not $process.HasExited) {
                    Start-Sleep -Milliseconds 1000
                    $process.Refresh()
                    if ($process.HasExited) {
                        throw "KetupaView exited immediately after launch (PID $($process.Id))."
                    }
                    Write-Host "KetupaView launched in the logged-in Windows desktop (PID $($process.Id), $Preset)."
                    return
                }
            } catch {
                if ($_.Exception.Message -like 'KetupaView exited immediately*') { throw }
                # Access-denied process enumeration must not produce false success.
            }
        }
    }
    $info = Get-ScheduledTaskInfo -TaskName $appTaskName -ErrorAction SilentlyContinue
    $taskResult = if ($info) { $info.LastTaskResult } else { 'unknown' }
    throw "Task Scheduler did not launch KetupaView within 15 seconds. Confirm $account is logged into the VM desktop, then check $appTaskName in Task Scheduler (last result: $taskResult)."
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
        CheckAppStopped { Assert-AppStopped }
        StartApp { Start-App }
        StartGui { Start-GuiTests }
        GuiStatus { Show-GuiStatus }
    }
    exit 0
}
catch {
    Write-Error $_
    exit 1
}
