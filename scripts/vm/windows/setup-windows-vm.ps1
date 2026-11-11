[CmdletBinding()]
param(
 [Parameter(Mandatory=$true)][string]$QtMsvcRoot,
 [Parameter(Mandatory=$true)][string]$VcpkgRoot,
 [switch]$InstallSshServer,
 [switch]$RegisterGuiTask
)
$ErrorActionPreference = 'Stop'
foreach($path in @((Join-Path $QtMsvcRoot 'bin\windeployqt.exe'),(Join-Path $QtMsvcRoot 'plugins\imageformats\qtiff.dll'),(Join-Path $QtMsvcRoot 'plugins\multimedia\ffmpegmediaplugin.dll'),(Join-Path $VcpkgRoot 'scripts\buildsystems\vcpkg.cmake'))) {
 if(-not (Test-Path $path)) { throw "Missing required dependency: $path" }
}
foreach($name in @('cmake.exe','ctest.exe','ninja.exe','git.exe','tar.exe','robocopy.exe')) {
 if(-not (Get-Command $name -ErrorAction SilentlyContinue)) { throw "Missing $name in PATH" }
}
$vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
if(-not (Test-Path $vswhere)) { throw "Install Visual Studio C++ workload (vswhere missing)." }
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1
if(-not $vs) { throw 'MSVC x64 build tools missing.' }
[Environment]::SetEnvironmentVariable('QT_MSVC_ROOT',(Resolve-Path $QtMsvcRoot).Path,'User')
[Environment]::SetEnvironmentVariable('VCPKG_ROOT',(Resolve-Path $VcpkgRoot).Path,'User')
$root = Join-Path $env:USERPROFILE 'KetupaViewVM'
New-Item -ItemType Directory -Force -Path $root,(Join-Path $root 'tools'),(Join-Path $root 'reports'),(Join-Path $root 'build') | Out-Null
if($InstallSshServer) {
 $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
 $principal = New-Object Security.Principal.WindowsPrincipal($identity)
 if(-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { throw 'Use elevated PowerShell for -InstallSshServer' }
 Add-WindowsCapability -Online -Name OpenSSH.Server~~~~0.0.1.0 | Out-Null
 Set-Service sshd -StartupType Automatic
 Start-Service sshd
 if(-not (Get-NetFirewallRule -Name 'OpenSSH-Server-In-TCP' -ErrorAction SilentlyContinue)) {
  New-NetFirewallRule -Name 'OpenSSH-Server-In-TCP' -Direction Inbound -Protocol TCP -LocalPort 22 -Action Allow | Out-Null
 }
}
if($RegisterGuiTask) {
 $worker = Join-Path $root 'tools\gui-worker.ps1'
 if(-not (Test-Path $worker)) { throw "Sync from Linux first: $worker missing" }
 $action = New-ScheduledTaskAction -Execute 'powershell.exe' -Argument ('-NoProfile -ExecutionPolicy Bypass -File "' + $worker + '"')
 $principal = New-ScheduledTaskPrincipal -UserId ([Security.Principal.WindowsIdentity]::GetCurrent().Name) -LogonType Interactive -RunLevel Limited
 $settings = New-ScheduledTaskSettingsSet -ExecutionTimeLimit (New-TimeSpan -Hours 4)
 Register-ScheduledTask -TaskName KetupaViewVmGuiTests -Action $action -Principal $principal -Settings $settings -Force | Out-Null
}
Write-Host 'VM prerequisites configured for this Windows user.'
