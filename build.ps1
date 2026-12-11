# Run in the Visual Studio 2022 x64 developer shell (CMake, Ninja, Git and CUDA on PATH).
param(
    [ValidateSet('Standalone','VST3','Both')][string]$Target = 'Standalone',
    [switch]$Portable,
    [switch]$CuDNN,
    [string]$CudaArchitectures = '120',
    [string]$EngineBuild,
    [string]$AppBuild,
    [string]$AudioCppSource,
    [string]$EngineBin,
    [string]$JuceSource
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
function Run([string]$exe, [string[]]$argsList) {
    & $exe @argsList
    if ($LASTEXITCODE -ne 0) { throw "$exe failed ($LASTEXITCODE)" }
}
function GeneratorArgs([string]$build) {
    # An existing cache already specifies its generator and architecture.
    if (!(Test-Path -LiteralPath (Join-Path $build 'CMakeCache.txt'))) { '-G'; 'Ninja' }
}
if ($Portable -and $CuDNN) { throw 'The portable configuration excludes cuDNN.' }
if (!$EngineBuild) { $EngineBuild = Join-Path $root $(if ($Portable) {'build-engine-public'} else {'build-engine'}) }
if (!$AppBuild) { $AppBuild = Join-Path $root $(if ($Portable) {'build-app-public'} else {'build-app'}) }
if ($Portable) { $CudaArchitectures = '75-real;86-real;89-real;120-real' }
if ($EngineBin -and !$AudioCppSource) { throw 'Specify the matching -AudioCppSource with -EngineBin.' }
if (!$AudioCppSource) { $AudioCppSource = Join-Path $root 'deps/audio.cpp' }
$revision = 'df0646611218c71a6684fceaf0e8408b7d46deb4'

if (!$EngineBin) {
    if (!(Test-Path -LiteralPath $AudioCppSource)) {
        New-Item -ItemType Directory -Force (Split-Path $AudioCppSource -Parent) | Out-Null
        Run 'git' @('clone','https://github.com/0xShug0/audio.cpp.git',$AudioCppSource)
    }
    if (!(Test-Path -LiteralPath (Join-Path $AudioCppSource '.git'))) {
        throw 'Engine builds require an audio.cpp Git checkout. Use -EngineBin to reuse a verified build.'
    }
    Run 'git' @('-C',$AudioCppSource,'checkout','--detach',$revision)
    Run 'git' @('-C',$AudioCppSource,'submodule','update','--init','--recursive')
    foreach ($name in @('audio.cpp-mrt3-live-events-only.patch','audio.cpp-mrt3-live-controls.patch','audio.cpp-utf8-model.patch')) {
        $patch = Join-Path $root "patches/$name"
        & git -C $AudioCppSource apply --check $patch 2>$null
        if ($LASTEXITCODE -eq 0) { Run 'git' @('-C',$AudioCppSource,'apply',$patch) }
        else { Run 'git' @('-C',$AudioCppSource,'apply','--reverse','--check',$patch) }
    }
    $engineArgs = @('-S',$AudioCppSource,'-B',$EngineBuild) + @(GeneratorArgs $EngineBuild) +
        @('-DCMAKE_BUILD_TYPE=Release','-DENGINE_ENABLE_CUDA=ON',"-DCMAKE_CUDA_ARCHITECTURES=$CudaArchitectures",
          '-DAUDIOCPP_BUILD_C_API=ON','-DAUDIOCPP_MAGENTA_LIVE_EVENTS_ONLY=ON',
          '-DENGINE_BUILD_TESTS=OFF','-DENGINE_BUILD_MODEL_TESTS=OFF')
    if ($CuDNN) { $engineArgs += '-DGGML_CUDA_CUDNN_CONV2D=ON' }
    if ($Portable) {
        $engineArgs += @('-DAUDIOCPP_MODEL_SET=custom','-DAUDIOCPP_MODELS=magenta_realtime_3',
            '-DCMAKE_CXX_FLAGS=/DWIN32 /D_WINDOWS /EHsc /utf-8','-DENGINE_ENABLE_NATIVE_CPU=OFF','-DGGML_NATIVE=OFF',
            '-DGGML_AVX=OFF','-DGGML_AVX2=OFF','-DGGML_FMA=OFF','-DGGML_F16C=OFF','-DGGML_BMI2=OFF','-DGGML_SSE42=OFF',
            '-DGGML_CUDA_CUDNN_CONV2D=OFF','-DGGML_CUDA_CUDNN_CONV3D=OFF')
    }
    Run 'cmake' $engineArgs
    Run 'cmake' @('--build',$EngineBuild,'--config','Release','--target','audiocpp','--parallel')
    $cache = Get-Content -LiteralPath (Join-Path $EngineBuild 'CMakeCache.txt')
    $EngineBin = Join-Path $EngineBuild $(if ($cache -match '^CMAKE_CONFIGURATION_TYPES:[^=]+=.+') {'bin/Release'} else {'bin'})
}
$AudioCppSource = (Resolve-Path -LiteralPath $AudioCppSource).Path
$EngineBin = (Resolve-Path -LiteralPath $EngineBin).Path
$appArgs = @('-S',$root,'-B',$AppBuild) + @(GeneratorArgs $AppBuild) +
    @('-DCMAKE_BUILD_TYPE=Release',"-DAUDIOCPP_SOURCE=$AudioCppSource","-DAUDIOCPP_BIN=$EngineBin")
if ($Portable) { $appArgs += '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded' }
if ($JuceSource) { $appArgs += "-DFETCHCONTENT_SOURCE_DIR_JUCE=$((Resolve-Path -LiteralPath $JuceSource).Path)" }
Run 'cmake' $appArgs
$runtime = Get-ChildItem -LiteralPath $EngineBin -Filter '*.dll' -File
if ($Target -in 'Standalone','Both') {
    Run 'cmake' @('--build',$AppBuild,'--config','Release','--target','AIJam','--parallel')
    $runtime | Copy-Item -Destination (Join-Path $AppBuild 'AIJam_artefacts/Release')
}
if ($Target -in 'VST3','Both') {
    Run 'cmake' @('--build',$AppBuild,'--config','Release','--target','AIJamPlugin_VST3','--parallel')
    $runtime | Copy-Item -Destination (Join-Path $AppBuild 'AIJamPlugin_artefacts/Release/VST3/AI Jam.vst3/Contents/x86_64-win')
}
Write-Host "Built $Target in $AppBuild. Running it requires the matching CUDA runtime DLLs."
