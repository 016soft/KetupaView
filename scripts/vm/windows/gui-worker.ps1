$ErrorActionPreference = 'Stop'
$root = Join-Path $env:USERPROFILE 'KetupaViewVM'
$request = Join-Path $root 'gui-request.json'
if(-not (Test-Path $request)) { exit 1 }
$r = Get-Content -Raw $request | ConvertFrom-Json
if($r.run_id -notmatch '^[A-Za-z0-9_-]{1,80}$' -or $r.preset -notin @('windows-debug','windows-release')) { exit 1 }
$reports = Join-Path $root 'reports'
$status = Join-Path $reports ("gui-" + $r.run_id + ".json")
function Write-Status($state,$code) {
 @{run_id=$r.run_id;state=$state;exit_code=$code} | ConvertTo-Json -Compress | Set-Content -LiteralPath $status -Encoding UTF8
}
Write-Status 'running' $null
$code = 1
try {
 $build = Join-Path (Join-Path $root 'build') $r.preset
 if(-not (Test-Path (Join-Path $build 'CTestTestfile.cmake'))) { throw "No build: $build" }
 $args = @('--test-dir',$build,'--output-on-failure','--output-junit',(Join-Path $reports ("gui-" + $r.run_id + ".xml")))
 if($r.filter) { $args += @('-R',[string]$r.filter) }
 & ctest.exe @args *> (Join-Path $reports ("gui-" + $r.run_id + ".log"))
 $code = $LASTEXITCODE
} catch {
 ($_ | Out-String) | Add-Content -LiteralPath (Join-Path $reports ("gui-" + $r.run_id + ".log"))
 $code = 1
} finally {
 Write-Status 'finished' $code
}
exit $code
