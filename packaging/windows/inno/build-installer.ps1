param(
    [Parameter(Mandatory = $true)]
    [string] $PackageDirectory,
    [Parameter(Mandatory = $true)]
    [string] $OutputDirectory,
    [string] $Compiler = 'ISCC.exe'
)

$ErrorActionPreference = 'Stop'
$PackageDirectory = (Resolve-Path $PackageDirectory).Path
$OutputDirectory = [System.IO.Path]::GetFullPath($OutputDirectory)
if (Test-Path $OutputDirectory) {
    throw "Refusing to overwrite existing installer output directory: $OutputDirectory"
}
$compilerCommand = Get-Command $Compiler -ErrorAction SilentlyContinue
if (!$compilerCommand) {
    throw 'Inno Setup 6 ISCC.exe was not found; install it before building the installer.'
}
if (!(Test-Path (Join-Path $PackageDirectory 'ketupaview.exe'))) {
    throw 'The input is not a KetupaView package-release.ps1 deployment directory.'
}
. (Join-Path $PSScriptRoot '..\version-metadata.ps1')
$versionMetadata = Read-KetupaViewVersionMetadata `
    -MetadataFile (Join-Path $PackageDirectory 'ketupaview-version.json') `
    -Executable (Join-Path $PackageDirectory 'ketupaview.exe')

New-Item -ItemType Directory -Path $OutputDirectory | Out-Null
$script = Join-Path $PSScriptRoot 'ketupaview.iss'
$arguments = @(
    "/DKETUPAVIEW_PACKAGE_DIR=$PackageDirectory",
    "/DKETUPAVIEW_VERSION=$($versionMetadata.version)",
    "/O$OutputDirectory",
    $script
)
& $compilerCommand.Source @arguments
if ($LASTEXITCODE -ne 0) {
    throw "Inno Setup compiler failed with exit code $LASTEXITCODE"
}
$installer = Join-Path $OutputDirectory 'KetupaView-Setup.exe'
if (!(Test-Path $installer)) {
    throw "Expected installer output was not created: $installer"
}
Write-Host "Created local unsigned KetupaView installer: $installer"
