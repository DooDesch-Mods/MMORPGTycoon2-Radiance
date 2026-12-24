# Builds, compiles every shader variant with the changes of the mod, then takes the pictures. full_run.ps1 TAG FRAGMENTS VIEW ...
param([Parameter(Mandatory)][string]$Tag, [Parameter(Mandatory)][string]$Fragments, [Parameter(ValueFromRemainingArguments)][string[]]$Views)
$mod = (Resolve-Path "$PSScriptRoot\..").Path; $lab = (Resolve-Path "$mod\..\_game-test").Path
python -X utf8 "$lab\lab_slot.py" build 'Radiance (Beleuchtung)' -- pwsh -NoProfile -File "$mod\tools\build.ps1" -Lab *>&1 | Tee-Object -Variable built
if (-not ($built -match 'info: build ok')) { 'error: no build, no run'; exit 1 }
$files = @(Get-ChildItem $Fragments -Filter *.frag | ForEach-Object Name); $bad = 0
Push-Location $Fragments
for ($i = 0; $i -lt $files.Count; $i += 150) {
    $answer = & "$mod\build\Release\bench.exe" check @($files[$i..([math]::Min($i + 149, $files.Count - 1))])
    if ($LASTEXITCODE) { $bad++; $answer -notmatch ' ok$|without the mod too$' | Select-Object -First 12 }
}
Pop-Location
if ($bad) { 'error: shaders do not compile, no run'; exit 1 }
"info: $($files.Count) shader variants checked"
python -u "$lab\lab_slot.py" run 'Radiance (Beleuchtung)' -- python -u "$mod\lab\pictures.py" $Tag package @Views
exit $LASTEXITCODE
