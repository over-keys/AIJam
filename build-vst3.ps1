# Run after the successful standalone build, from the same project directory.
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
if (!(Test-Path '.\build-app\CMakeCache.txt')) { throw 'Build the standalone dependencies using build.ps1 first.' }
# Regenerate the existing VS solution before referring to the new target.
& cmake -S . -B .\build-app
if ($LASTEXITCODE -ne 0) { throw "CMake configuration failed ($LASTEXITCODE)" }
& cmake --build .\build-app --config Release --target AIJamPlugin_VST3 --parallel
if ($LASTEXITCODE -ne 0) { throw "VST3 build failed ($LASTEXITCODE)" }
Write-Host 'Built VST3. Copy the entire AI Jam.vst3 bundle from build-app/AIJamPlugin_artefacts/Release/VST3 to your host VST3 folder.'
