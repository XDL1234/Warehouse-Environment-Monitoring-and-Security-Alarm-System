param([string]$Keil = "D:\keil5\UV4\UV4.exe")
$ErrorActionPreference = 'Stop'
$base = Split-Path -Parent $PSScriptRoot
if (-not (Test-Path -LiteralPath $Keil)) { throw "Pass the path to UV4.exe with -Keil" }
$targets = @(
    @{project = 'USER\BoardB_Gateway.uvprojx'; log = 'OBJ\B\BoardB_Gateway.build_log.htm'},
    @{project = 'A_DEMO\NodeA_RadioTest.uvprojx'; log = 'OBJ\A\NodeA_RadioTest.build_log.htm'}
)
foreach ($t in $targets) {
    $p = Start-Process -FilePath $Keil -WorkingDirectory $base -ArgumentList "-r $($t.project) -j0" -PassThru -Wait -WindowStyle Hidden
    $log = Get-Content -LiteralPath (Join-Path $base $t.log)
    $log | Select-String 'Program Size|[Ee]rror|[Ww]arning|Build Time'
    if ($p.ExitCode -ne 0 -or -not ($log -match '0 Error\(s\), 0 Warning\(s\)')) {
        throw "Check the build log for $($t.project)"
    }
}
& python (Join-Path $PSScriptRoot "verify_hex.py")
if ($LASTEXITCODE -ne 0) { throw "HEX verification failed" }
