# Creates PRIVATE Windows test candidates; does not publish anything.
# Use a clean Windows build machine with VS2022, CMake, Git, CUDA 12.9+.
param(
    [switch]$IncludeCudaRuntime,
    [switch]$UseExistingBuild,
    [string]$AudioCppSource,
    [string]$JuceSource,
    [string]$VCRedistRoot,
    [string]$CudaLicense
)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$version = '0.5.2'
$arch = '75-real;86-real;89-real;120-real'
$engineBuild = 'build-engine-public'
$appBuild = 'build-app-public'
$dist = Join-Path $PSScriptRoot 'dist'
$stage = Join-Path $dist ('candidate-' + [guid]::NewGuid().ToString('N'))
if (!$IncludeCudaRuntime -or !$CudaLicense -or !(Test-Path -LiteralPath $CudaLicense -PathType Leaf)) {
    throw 'A private portable candidate requires the CUDA runtime and its matching SDK license file.'
}
if (!$UseExistingBuild) {
    & .\build.ps1 -CudaArchitectures $arch -EngineBuildName $engineBuild -AppBuildName $appBuild -BuildVST3
}
if (!$AudioCppSource) { $AudioCppSource = Join-Path $PSScriptRoot 'deps/audio.cpp' }
if (!$JuceSource) { $JuceSource = Join-Path $PSScriptRoot "$appBuild/_deps/juce-src" }
$engineCache = Get-Content "$engineBuild\CMakeCache.txt"
foreach ($setting in @("CMAKE_CUDA_ARCHITECTURES:[^=]+=$arch", 'AUDIOCPP_MAGENTA_LIVE_EVENTS_ONLY:BOOL=ON', 'ENGINE_ENABLE_NATIVE_CPU:BOOL=OFF', 'GGML_NATIVE:BOOL=OFF', 'GGML_CUDA_CUDNN_CONV2D:BOOL=OFF', 'GGML_CUDA_CUDNN_CONV3D:BOOL=OFF')) {
    if (!($engineCache -match ('^' + $setting + '$'))) { throw "Unexpected engine configuration: $setting" }
}
$standalone = Join-Path $PSScriptRoot "$appBuild\AIJam_artefacts\Release"
$vst = Join-Path $PSScriptRoot "$appBuild\AIJamPlugin_artefacts\Release\VST3\AI Jam.vst3"
if (!(Test-Path "$standalone\AI Jam.exe") -or !(Test-Path "$standalone\audiocpp.dll") -or !(Test-Path $vst)) { throw 'Expected build outputs missing.' }
$pluginBinary = Join-Path $vst 'Contents\x86_64-win\AI Jam.vst3'
if (!(Test-Path $pluginBinary) -or !(Test-Path (Join-Path (Split-Path $pluginBinary) 'audiocpp.dll'))) { throw 'Expected VST3 binary or engine missing.' }
$dumpbin = (Get-Command dumpbin.exe -ErrorAction Stop).Source
if (!$VCRedistRoot) { $VCRedistRoot = Join-Path $env:VCToolsRedistDir 'x64' }
$vcDirs = @((Join-Path $VCRedistRoot 'Microsoft.VC143.CRT'),(Join-Path $VCRedistRoot 'Microsoft.VC143.OpenMP'))
# Match the toolkit chosen by CMake, not a random CUDA installation on PATH.
$cudaCache = Get-Content "$engineBuild\CMakeCache.txt" | Where-Object { $_ -match '^CMAKE_CUDA_COMPILER:[^=]+=' } | Select-Object -First 1
if (!$cudaCache) { throw 'Cannot determine the CUDA compiler from the engine CMake cache.' }
$nvcc = ($cudaCache -split '=',2)[1]
$cudaRoot = Split-Path (Split-Path $nvcc -Parent) -Parent
if ((Split-Path $cudaRoot -Leaf) -eq 'bin') { $cudaRoot = Split-Path $cudaRoot -Parent }
$cudaDirs = @((Join-Path $cudaRoot 'bin'),(Join-Path $cudaRoot 'bin\x64'))
$report = New-Object 'System.Collections.Generic.List[string]'
$report.Add("AI Jam $version | CUDA architectures requested: $arch")
$report.Add('Private release candidate. Inspect all dependencies and licenses before public distribution.')
function Add-Runtime([string]$binaryDir) {
    # Inspect PE imports recursively, including dependencies introduced by staged CUDA DLLs.
    $seen = @{}
    $report.Add("--- $(Split-Path -Leaf $binaryDir) ---")
    do {
        $pending = @(Get-ChildItem -LiteralPath $binaryDir -File | Where-Object { $_.Extension -in '.exe','.dll','.vst3' -and !$seen.ContainsKey($_.Name) })
        foreach ($file in $pending) {
            $seen[$file.Name] = $true
            $lines = & $dumpbin /dependents $file.FullName
            if ($LASTEXITCODE -ne 0) { throw "dumpbin failed: $($file.Name)" }
            $report.Add("--- $($file.Name) ---")
            foreach ($line in $lines) {
                if ($line -notmatch '^\s+([A-Za-z0-9_.-]+\.dll)\s*$') { continue }
                $name = $Matches[1]
                if (Test-Path (Join-Path $binaryDir $name)) { $report.Add("$name [bundled]"); continue }
                # Never copy the NVIDIA display driver, OS DLLs or arbitrary PATH DLLs.
                if ($name -match '^(cudart|cublas|cublasLt|cufft|curand|cusolver|cusparse|nvrtc|nvrtc-builtins|nvJitLink)64_[\w.-]+\.dll$') {
                    if ($IncludeCudaRuntime) {
                        $source = $cudaDirs | ForEach-Object { Join-Path $_ $name } | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
                        if (!$source) { throw "Required CUDA DLL unavailable in matching Toolkit: $name" }
                        Copy-Item -LiteralPath $source -Destination $binaryDir
                        $report.Add("$name [CUDA Toolkit candidate; license review required]")
                    } else { $report.Add("$name [external CUDA runtime required]") }
                } elseif ($name -match '^(api-ms-win-|ext-ms-win-)' -or $name -ieq 'nvcuda.dll') {
                    $report.Add("$name [Windows or GPU driver]")
                } elseif ($name -match '^(vcruntime|msvcp|vcomp|concrt)[\w.-]*\.dll$') {
                    $source = $vcDirs | ForEach-Object { Join-Path $_ $name } | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
                    if (!$source) { throw "Required Microsoft redistributable DLL unavailable: $name" }
                    Copy-Item -LiteralPath $source -Destination $binaryDir
                    $report.Add("$name [Microsoft app-local REDIST candidate]")
                } elseif (Test-Path (Join-Path "$env:windir\System32" $name)) {
                    $report.Add("$name [system on build machine; verify on clean PC]")
                } else { throw "Unresolved dependency: $name ($($file.Name)). Review before packaging." }
            }
        }
    } while ($pending.Count -gt 0)
}
function Copy-Notices([string]$source,[string]$dest) {
    if (!(Test-Path $source)) { throw "Missing dependency source: $source" }
    $source = (Resolve-Path $source).Path
    Get-ChildItem -LiteralPath $source -Recurse -File | Where-Object { $_.Name -match '(LICENSE|LICENCE|COPYING|NOTICE|COPYRIGHT)'  -and $_.FullName -notmatch '[\\/]\.git[\\/]' } | ForEach-Object {
        $rel = $_.FullName.Substring($source.Length + 1)
        $target = Join-Path $dest $rel
        New-Item -ItemType Directory -Force (Split-Path $target) | Out-Null
        Copy-Item -LiteralPath $_.FullName -Destination $target
    }
}
$standStage = Join-Path $stage 'AIJam-Standalone'
$vstStage = Join-Path $stage 'AIJam-VST3'
New-Item -ItemType Directory -Force $standStage,$vstStage | Out-Null
Copy-Item -LiteralPath "$standalone\AI Jam.exe" -Destination $standStage
Get-ChildItem -LiteralPath $standalone -Filter '*.dll' -File | Copy-Item -Destination $standStage
Copy-Item -LiteralPath $vst -Destination $vstStage -Recurse
Add-Runtime $standStage
Add-Runtime (Join-Path $vstStage 'AI Jam.vst3\Contents\x86_64-win')
foreach ($dest in @($standStage,$vstStage)) {
    foreach ($file in @('LICENSE','NOTICE.md','docs/QUICKSTART.md','docs/QUICKSTART.ja.md','docs/SOURCE-AND-LICENSES.md')) { Copy-Item -LiteralPath $file -Destination $dest }
    Copy-Notices $AudioCppSource (Join-Path $dest 'ThirdPartyLicenses/audio.cpp')
    Copy-Notices $JuceSource (Join-Path $dest 'ThirdPartyLicenses/JUCE')
    if ($IncludeCudaRuntime) {
        $cudaNotices = Join-Path $dest 'ThirdPartyLicenses/CUDA'
        New-Item -ItemType Directory -Force $cudaNotices | Out-Null
        Copy-Item -LiteralPath $CudaLicense -Destination $cudaNotices
    }
    $asioLicense = Join-Path $JuceSource 'modules/juce_audio_devices/native/asio/LICENSE.txt'
    if (!(Test-Path -LiteralPath $asioLicense -PathType Leaf)) { throw 'ASIO SDK notice missing.' }
    $report | Set-Content -Encoding UTF8 (Join-Path $dest 'DEPENDENCIES.txt')
}
# ZipFile avoids the 2 GiB individual input-file restriction of Compress-Archive.
Add-Type -AssemblyName System.IO.Compression.FileSystem
foreach ($pair in @(@($standStage,"AIJam-$version-Windows-Standalone-CANDIDATE.zip"),@($vstStage,"AIJam-$version-Windows-VST3-CANDIDATE.zip"))) {
    $zip = Join-Path $stage $pair[1]
    [System.IO.Compression.ZipFile]::CreateFromDirectory($pair[0],$zip,[System.IO.Compression.CompressionLevel]::Optimal,$false)
    if ((Get-Item $zip).Length -ge 2GB) { throw "Release asset is >=2 GiB: $zip" }
    (Get-FileHash $zip -Algorithm SHA256).Hash + '  ' + (Split-Path $zip -Leaf) | Set-Content -Encoding ASCII "$zip.sha256"
    Write-Host $zip
}
Write-Host 'PRIVATE CANDIDATES ONLY. Complete docs/RELEASING.md before publishing.'
