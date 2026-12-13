# Run in the same x64 VS developer shell as build.ps1.
[CmdletBinding()]
param([string]$OutputDirectory = 'dist')
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$redist = Join-Path $env:VCToolsRedistDir 'x64'
if (!(Test-Path -LiteralPath (Join-Path $redist 'Microsoft.VC143.CRT/msvcp140.dll'))) {
    throw 'Missing VS 2022 x64 redistributables. Run vcvars64.bat first.'
}
$license = Join-Path $env:RUNNER_TEMP 'NVIDIA-CUDA-12.9.1-EULA.pdf'
curl.exe --fail --location --retry 3 --output $license https://docs.nvidia.com/cuda/archive/12.9.1/pdf/EULA.pdf
if ($LASTEXITCODE -ne 0 -or (Get-FileHash -LiteralPath $license).Hash -ne '8dfb8f9da1d5d2face9bfd22213aef8b311bda6a8c734e64f1dce1843cf7e56b') {
    throw 'CUDA 12.9.1 EULA download failed or changed. Review before packaging.'
}
$paths = @{
    Vst3Bundle = Join-Path $root 'build-app-public/AIJamPlugin_artefacts/Release/VST3/AI Jam.vst3'
    EngineBuild = Join-Path $root 'build-engine-public'
    AudioCppSource = Join-Path $root 'deps/audio.cpp'
    JuceSource = Join-Path $root 'build-app-public/_deps/juce-src'
    VCRedistRoot = $redist
    CudaLicense = $license
    OutputDirectory = $OutputDirectory
}
& (Join-Path $root 'prepare-release.ps1') @paths
$checksum = Get-Content -Raw -LiteralPath (Join-Path $OutputDirectory 'SHA256SUMS.txt')
if ($checksum.Trim() -cnotmatch '^([a-f0-9]{64})  (AIJam-\d+\.\d+\.\d+-Windows-VST3\.zip)$') {
    throw 'Unexpected VST3 release manifest.'
}
$hash = $Matches[1]
$zipName = $Matches[2]
if ((Get-FileHash -LiteralPath (Join-Path $OutputDirectory $zipName)).Hash -ne $hash) {
    throw 'VST3 ZIP checksum mismatch.'
}
@"
## Windows VST3 candidate

[Distribution terms / 配布条件]($env:GITHUB_SERVER_URL/$env:GITHUB_REPOSITORY/blob/$env:GITHUB_SHA/DISTRIBUTION-TERMS.md)

Unsigned. Extract the Actions artifact and test the inner **$zipName** on Windows.
Use the following build run ID and the SHA-256 of the tested ZIP when publishing.

- Build run ID: $env:GITHUB_RUN_ID
- Source: $env:GITHUB_SHA
- SHA-256: $hash
"@ | Add-Content -LiteralPath $env:GITHUB_STEP_SUMMARY
