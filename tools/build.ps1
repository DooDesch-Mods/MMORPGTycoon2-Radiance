# Builds the mod under the build lock that all sessions on this machine share.
param([string]$Framework = "$PSScriptRoot\..\..\_wt\fw-modding", [string]$Lock = "$PSScriptRoot\..\..\_game-test\BUILD_LOCK", [switch]$Lab)
$ErrorActionPreference = 'Stop'
$mod = (Resolve-Path "$PSScriptRoot\..").Path
$cmake = @(& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -find '**\cmake.exe')[0]
$name = "Radiance, pid $PID, $(Get-Date -Format HH:mm:ss)"
$end = (Get-Date).AddMinutes(90)
function Test-Mine { (Get-Content "$Lock\owner.txt" -ErrorAction SilentlyContinue) -eq $name }
while ($true) {
    try {
        New-Item -ItemType Directory $Lock -ErrorAction Stop | Out-Null
        Set-Content "$Lock\owner.txt" $name
        # The session before may still be removing its lock.
        Start-Sleep -Milliseconds 300
        if (Test-Mine) { break }
        "warn: the build lock went to $(Get-Content "$Lock\owner.txt" -ErrorAction SilentlyContinue)"
    }
    catch { if ((Get-Date) -gt $end) { "error: build lock stays taken: $($_.Exception.Message)"; exit 2 } }
    Start-Sleep -Milliseconds 300
}
"info: build lock taken $(Get-Date -Format HH:mm:ss)"
try {
    $me = Get-Process -Id $PID; $me.PriorityClass = 'BelowNormal'; $me.ProcessorAffinity = 15
    & $cmake -S $mod -B "$mod\build" "-DMT2FW_SOURCE=$((Resolve-Path $Framework).Path.Replace('\','/'))" "-DRADIANCE_LAB=$(if ($Lab) { 'ON' } else { 'OFF' })" | Select-Object -Last 2
    & $cmake --build "$mod\build" --config Release -- /m:2 /nodeReuse:false /v:m
    if ($LASTEXITCODE) { 'error: build failed'; exit 1 }
    'info: build ok'
} finally {
    if (Test-Mine) { Remove-Item $Lock -Force -Recurse -Confirm:$false } else { 'warn: the build lock belongs to another session, it stays' }
}
