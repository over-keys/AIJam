# Run from a PowerShell with git, CMake, Visual Studio 2022 C++ and CUDA 12.9+ installed.
param(
    [switch]$CuDNN,
    [string]$CudaArchitectures = "120",
    [string]$EngineBuildName = "build-engine",
    [string]$AppBuildName = "build-app",
    [switch]$BuildVST3
)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
function Run([string]$exe, [string[]]$argv) {
    & $exe @argv
    if ($LASTEXITCODE -ne 0) { throw "$exe failed ($LASTEXITCODE)" }
}
$root = $PSScriptRoot
$upstream = Join-Path $root 'deps/audio.cpp'
$revision = 'df0646611218c71a6684fceaf0e8408b7d46deb4'
if (!(Test-Path (Join-Path $upstream '.git'))) {
    New-Item -ItemType Directory -Force (Join-Path $root 'deps') | Out-Null
    Run 'git' @('clone','https://github.com/0xShug0/audio.cpp.git',$upstream)
}
Run 'git' @('-C',$upstream,'checkout','--detach',$revision)
Run 'git' @('-C',$upstream,'submodule','update','--init','--recursive')
# Apply only the pinned patch, or accept a checkout with the same patch already present.
foreach ($patchName in @('audio.cpp-mrt3-live-events-only.patch','audio.cpp-mrt3-live-controls.patch')) {
    $livePatch = Join-Path $root "patches/$patchName"
    & git -C $upstream apply --check $livePatch
    if ($LASTEXITCODE -eq 0) {
        Run 'git' @('-C',$upstream,'apply',$livePatch)
    } else {
        Run 'git' @('-C',$upstream,'apply','--reverse','--check',$livePatch)
    }
}
$engineBuild = Join-Path $root $EngineBuildName
$argsEngine = @('-S',$upstream,'-B',$engineBuild,'-G','Visual Studio 17 2022','-A','x64','-DENGINE_ENABLE_CUDA=ON',"-DCMAKE_CUDA_ARCHITECTURES=$CudaArchitectures",'-DAUDIOCPP_BUILD_C_API=ON','-DAUDIOCPP_MAGENTA_LIVE_EVENTS_ONLY=ON','-DENGINE_BUILD_TESTS=OFF','-DENGINE_BUILD_MODEL_TESTS=OFF')
if ($CuDNN) { $argsEngine += '-DGGML_CUDA_CUDNN_CONV2D=ON' }
elseif ($EngineBuildName -eq 'build-engine-public') {
    $argsEngine += @('-DCMAKE_CXX_FLAGS=/DWIN32 /D_WINDOWS /EHsc /utf-8','-DENGINE_ENABLE_NATIVE_CPU=OFF','-DGGML_NATIVE=OFF','-DGGML_AVX=OFF','-DGGML_AVX2=OFF','-DGGML_FMA=OFF','-DGGML_F16C=OFF','-DGGML_BMI2=OFF','-DGGML_SSE42=OFF','-DGGML_CUDA_CUDNN_CONV2D=OFF','-DGGML_CUDA_CUDNN_CONV3D=OFF')
}
Run 'cmake' $argsEngine
Run 'cmake' @('--build',$engineBuild,'--config','Release','--target','audiocpp','--parallel')
$dll = Get-ChildItem $engineBuild -Recurse -Filter audiocpp.dll | Where-Object { $_.FullName -match 'Release' } | Select-Object -First 1
if (!$dll) { throw 'Cannot find Release audiocpp.dll' }
if (!(Test-Path (Join-Path $dll.DirectoryName 'audiocpp.lib'))) { throw 'Cannot find audiocpp.lib alongside DLL' }
$argsApp = @('-S',$root,'-B',(Join-Path $root $AppBuildName),'-G','Visual Studio 17 2022','-A','x64',"-DAUDIOCPP_SOURCE=$upstream","-DAUDIOCPP_BIN=$($dll.DirectoryName)")
if ($AppBuildName -eq 'build-app-public') { $argsApp += '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded' }
Run 'cmake' $argsApp
Run 'cmake' @('--build',(Join-Path $root $AppBuildName),'--config','Release','--target','AIJam','--parallel')
if ($BuildVST3) {
    Run 'cmake' @('--build',(Join-Path $root $AppBuildName),'--config','Release','--target','AIJamPlugin_VST3','--parallel')
}
Write-Host "Built in $AppBuildName (check CUDA runtime DLL availability)."
