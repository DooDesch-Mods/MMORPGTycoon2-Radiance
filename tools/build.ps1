# Builds the mod under the build lock that all sessions on this machine share.
param([string]$Framework = "$PSScriptRoot\..\..\_wt\fw-modding", [string]$Lock = "$PSScriptRoot\..\..\_game-test\BUILD_LOCK", [switch]$Lab)
$ErrorActionPreference = 'Stop'
$mod = (Resolve-Path "$PSScriptRoot\..").Path
$cmake = @(& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -find '**\cmake.exe')[0]
$end = (Get-Date).AddMinutes(90)
while ($true) {
    try { New-Item -ItemType Directory $Lock -ErrorAction Stop | Out-Null; break }
    catch { if ((Get-Date) -gt $end) { "error: build lock stays taken: $(Get-Content "$Lock\owner.txt")"; exit 2 }; Start-Sleep 2 }
}
try {
    Set-Content "$Lock\owner.txt" "Radiance, $(Get-Date -Format HH:mm:ss)"
    $me = Get-Process -Id $PID; $me.PriorityClass = 'BelowNormal'; $me.ProcessorAffinity = 15
    & $cmake -S $mod -B "$mod\build" "-DMT2FW_SOURCE=$((Resolve-Path $Framework).Path.Replace('\','/'))" "-DRADIANCE_LAB=$(if ($Lab) { 'ON' } else { 'OFF' })" | Select-Object -Last 2
    & $cmake --build "$mod\build" --config Release -- /m:2 /nodeReuse:false /v:m
    if ($LASTEXITCODE) { 'error: build failed'; exit 1 }
    'info: build ok'
} finally { Remove-Item "$Lock\owner.txt", $Lock -Force -Recurse -Confirm:$false }
