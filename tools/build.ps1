# Builds the mod. On a machine that several sessions share, run it through _game-test/lab_slot.py build.
param([string]$Framework = "$PSScriptRoot\..\..\_wt\fw-modding", [switch]$Lab)
$ErrorActionPreference = 'Stop'
$mod = (Resolve-Path "$PSScriptRoot\..").Path
$cmake = @(& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -find '**\cmake.exe')[0]
$me = Get-Process -Id $PID; $me.PriorityClass = 'BelowNormal'; $me.ProcessorAffinity = 15
& $cmake -S $mod -B "$mod\build" "-DMT2FW_SOURCE=$((Resolve-Path $Framework).Path.Replace('\','/'))" "-DRADIANCE_LAB=$(if ($Lab) { 'ON' } else { 'OFF' })" | Select-Object -Last 2
& $cmake --build "$mod\build" --config Release -- /m:2 /nodeReuse:false /v:m
if ($LASTEXITCODE) { 'error: build failed'; exit 1 }
'info: build ok'
