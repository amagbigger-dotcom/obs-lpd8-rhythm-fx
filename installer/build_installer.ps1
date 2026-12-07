param(
    [string]$DllPath = ""
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$distDir = Join-Path $repoRoot "dist"
$workDir = Join-Path $repoRoot "build\installer_tmp"
$stagingDir = Join-Path $workDir "staging"
$payloadZip = Join-Path $workDir "payload.zip"
$outExe = Join-Path $distDir "OBS-LPD8-Rhythm-FX-v0.13.1-Setup.exe"

New-Item -ItemType Directory -Force -Path $distDir, $workDir | Out-Null
Remove-Item (Join-Path $distDir "staging") -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item (Join-Path $distDir "payload.zip") -Force -ErrorAction SilentlyContinue

if ($DllPath -and (Test-Path $DllPath)) {
    $dllSource = (Resolve-Path $DllPath).Path
} elseif (Test-Path "C:\Program Files\obs-studio\obs-plugins\64bit\obs-lpd8-rhythm-fx.dll") {
    $dllSource = "C:\Program Files\obs-studio\obs-plugins\64bit\obs-lpd8-rhythm-fx.dll"
} elseif (Test-Path (Join-Path $repoRoot "build\obs-lpd8-rhythm-fx.dll")) {
    $dllSource = Join-Path $repoRoot "build\obs-lpd8-rhythm-fx.dll"
} else {
    throw "Nem található az obs-lpd8-rhythm-fx.dll"
}

if (Test-Path $stagingDir) { Remove-Item $stagingDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path `
    (Join-Path $stagingDir "obs-plugins\64bit"), `
    (Join-Path $stagingDir "data\obs-plugins\obs-lpd8-rhythm-fx\effects"), `
    (Join-Path $stagingDir "data\obs-plugins\obs-lpd8-rhythm-fx\presets") | Out-Null

Copy-Item $dllSource (Join-Path $stagingDir "obs-plugins\64bit\obs-lpd8-rhythm-fx.dll") -Force
Copy-Item (Join-Path $repoRoot "data\effects\rhythm_fx_chain.effect") `
    (Join-Path $stagingDir "data\obs-plugins\obs-lpd8-rhythm-fx\effects\rhythm_fx_chain.effect") -Force

Get-ChildItem (Join-Path $repoRoot "data\presets\*.json") |
    Where-Object { $_.Name -ne "lpd8_rhythm_fx_preset_01.json" } |
    ForEach-Object {
        Copy-Item $_.FullName (Join-Path $stagingDir "data\obs-plugins\obs-lpd8-rhythm-fx\presets\$($_.Name)") -Force
    }

if (Test-Path $payloadZip) { Remove-Item $payloadZip -Force }
Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::CreateFromDirectory($stagingDir, $payloadZip, [System.IO.Compression.CompressionLevel]::Optimal, $false)

$csc = "C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if (-not (Test-Path $csc)) { throw "csc.exe nem található: $csc" }

$netDir = "C:\Windows\Microsoft.NET\Framework64\v4.0.30319"
& $csc `
    /nologo `
    /target:winexe `
    /platform:x64 `
    /optimize+ `
    /out:"$outExe" `
    /win32manifest:"$(Join-Path $PSScriptRoot 'app.manifest')" `
    /resource:"$payloadZip,payload.zip" `
    /reference:"$netDir\System.Windows.Forms.dll" `
    /reference:"$netDir\System.Drawing.dll" `
    /reference:"$netDir\System.IO.Compression.dll" `
    /reference:"$netDir\System.IO.Compression.FileSystem.dll" `
    "$(Join-Path $PSScriptRoot 'SetupMain.cs')"

if ($LASTEXITCODE -ne 0) { throw "csc fordítás sikertelen (exit=$LASTEXITCODE)" }

Get-Item $outExe | Select-Object FullName, Length
