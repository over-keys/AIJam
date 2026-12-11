# Overlay v0.5.2 files onto the existing successful project, then run this script.
# Reuses the existing build-app CMake cache, JUCE checkout, and built audio.cpp DLLs.
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
if (!(Test-Path '.\build-app\CMakeCache.txt')) {
    throw 'Existing build-app CMake cache not found. Use build.ps1 for a fresh build, or overlay this update on the existing project.'
}
& cmake --build .\build-app --config Release --target AIJam --parallel
if ($LASTEXITCODE -ne 0) { throw "Application build failed ($LASTEXITCODE)" }
Write-Host 'Built AI Jam v0.5.2. Launch the Release executable in build-app/AIJam_artefacts.'
