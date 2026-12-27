# Stages the reviewed Windows VST3 build and its runtime. Does not publish.
param(
    [Parameter(Mandatory=$true)][string]$Vst3Bundle,
    [Parameter(Mandatory=$true)][string]$EngineBuild,
    [Parameter(Mandatory=$true)][string]$AudioCppSource,
    [Parameter(Mandatory=$true)][string]$JuceSource,
    [Parameter(Mandatory=$true)][string]$VCRedistRoot,
    [Parameter(Mandatory=$true)][string]$CudaLicense,
    [Parameter(Mandatory=$true)][string]$OutputDirectory
)
$ErrorActionPreference = 'Stop'
$version = '0.2.10'
$dumpbin = (Get-Command dumpbin.exe -ErrorAction Stop).Source
$cache = Get-Content -Raw -LiteralPath (Join-Path $EngineBuild 'CMakeCache.txt')
$settings = @(
    'CMAKE_CUDA_ARCHITECTURES:[^=]+=75-real;86-real;89-real;120-real',
    'AUDIOCPP_MODEL_SET:STRING=custom', 'AUDIOCPP_MODELS:STRING=magenta_realtime_3',
    'AUDIOCPP_MAGENTA_LIVE_EVENTS_ONLY:BOOL=ON', 'ENGINE_ENABLE_NATIVE_CPU:BOOL=OFF',
    'GGML_NATIVE:BOOL=OFF', 'GGML_CUDA_CUDNN_CONV2D:BOOL=OFF', 'GGML_CUDA_CUDNN_CONV3D:BOOL=OFF'
)
foreach ($setting in $settings) {
    if ($cache -notmatch "(?m)^${setting}\r?$") { throw "Unexpected engine setting: $setting" }
}
if ($cache -notmatch '(?m)^CMAKE_CUDA_COMPILER:[^=]+=(.+?)[\r\n]+') { throw 'CUDA compiler missing from cache.' }
$nvcc = $Matches[1].Trim()
$cudaBin = Split-Path -Parent $nvcc
$nvccVersion = (& $nvcc --version) -join "`n"
if ($LASTEXITCODE -ne 0 -or $nvccVersion -notmatch '\bV12\.9\.86\b') { throw 'Expected CUDA 12.9 Update 1 (nvcc 12.9.86).' }
if (!(Test-Path -LiteralPath $CudaLicense -PathType Leaf) -or (Split-Path $CudaLicense -Leaf) -ne 'NVIDIA-CUDA-12.9.1-EULA.pdf') {
    throw 'Supply the full official NVIDIA-CUDA-12.9.1-EULA.pdf.'
}

$engineRelative = if ($cache -match '(?m)^CMAKE_CONFIGURATION_TYPES:[^=]+=.+') {'bin/Release'} else {'bin'}
$engineDll = Join-Path $EngineBuild "$engineRelative/audiocpp.dll"
$bundleDll = Join-Path $Vst3Bundle 'Contents/x86_64-win/audiocpp.dll'
$exports = & $dumpbin /exports $engineDll
if ($LASTEXITCODE -ne 0 -or !($exports -match 'audiocpp_model_load_utf8') -or !($exports -match '\baudiocpp_stream_update_mrt3_controls\s*$')) {
    throw 'The release engine lacks the UTF-8 model or MRT3 live-controls API.'
}
if ((Get-FileHash -LiteralPath $bundleDll).Hash -ne (Get-FileHash -LiteralPath $engineDll).Hash) {
    throw 'The VST3 bundle and release engine differ. Rebuild the VST3 with the selected engine.'
}

$output = New-Item -ItemType Directory -Force -Path $OutputDirectory
$stage = Join-Path $output.FullName 'AIJam-VST3'
$zip = Join-Path $output.FullName "AIJam-$version-Windows-VST3.zip"
$checksum = Join-Path $output.FullName 'SHA256SUMS.txt'
foreach ($path in @($stage, $zip, $checksum)) {
    if (Test-Path -LiteralPath $path) { throw "Use a fresh output directory: $path already exists." }
}
$bundle = Join-Path $stage 'AI Jam.vst3'
$binRelative = 'Contents/x86_64-win'
$bin = Join-Path $bundle $binRelative
$resources = Join-Path $bundle 'Contents/Resources'
New-Item -ItemType Directory -Path $bin,$resources -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $Vst3Bundle "$binRelative/AI Jam.vst3") -Destination $bin
Copy-Item -LiteralPath (Join-Path $Vst3Bundle 'Contents/Resources/moduleinfo.json') -Destination $resources
Copy-Item -LiteralPath $engineDll -Destination $bin
if ((Get-Content -Raw -LiteralPath (Join-Path $resources 'moduleinfo.json') | ConvertFrom-Json).Version -ne $version) {
    throw 'Unexpected plugin version.'
}

# CUDA 12.9.1 EULA section 2.6 allows versioned and architecture-specific names.
$cudaFiles = [ordered]@{
    'cudart64_12.dll' = 'CUDA Runtime / cudart.dll'
    'cublas64_12.dll' = 'CUDA BLAS / cublas.dll'
    'cublasLt64_12.dll' = 'CUDA BLAS / cublasLt.dll'
}
$redistDirs = @{}
foreach ($name in @('msvcp140.dll','vcruntime140.dll','vcruntime140_1.dll')) {
    $redistDirs[$name] = 'Microsoft.VC143.CRT'
}
$redistDirs['vcomp140.dll'] = 'Microsoft.VC143.OpenMP'
$seen = @{}
$dependencies = New-Object 'System.Collections.Generic.List[string]'
do {
    $pending = @(Get-ChildItem -LiteralPath $bin -File | Where-Object { !$seen.ContainsKey($_.Name) })
    foreach ($file in $pending) {
        $seen[$file.Name] = $true
        $dependencies.Add("[$($file.Name)]")
        $imports = & $dumpbin /dependents $file.FullName
        if ($LASTEXITCODE -ne 0) { throw "dumpbin failed: $($file.Name)" }
        foreach ($line in $imports) {
            if ($line -notmatch '^\s+([\w.-]+\.dll)\s*$') { continue }
            $dll = $Matches[1]
            if ($cudaFiles.Contains($dll)) {
                if (!(Test-Path -LiteralPath (Join-Path $bin $dll))) {
                    Copy-Item -LiteralPath (Join-Path $cudaBin $dll) -Destination $bin
                }
                $dependencies.Add("$dll (bundled CUDA)")
            } elseif ($redistDirs.ContainsKey($dll)) {
                if (!(Test-Path -LiteralPath (Join-Path $bin $dll))) {
                    Copy-Item -LiteralPath (Join-Path $VCRedistRoot "$($redistDirs[$dll])/$dll") -Destination $bin
                }
                $dependencies.Add("$dll (bundled Microsoft REDIST)")
            } elseif ($dll -ieq 'nvcuda.dll' -or $dll -match '^(api-ms-win-|ext-ms-win-)' -or
                      (Test-Path -LiteralPath (Join-Path "$env:windir/System32" $dll))) {
                $dependencies.Add("$dll (Windows or NVIDIA driver)")
            } else {
                throw "Unreviewed DLL import $dll in $($file.Name)"
            }
        }
    }
} while ($pending.Count)
foreach ($dll in $cudaFiles.Keys) {
    if (!$seen.ContainsKey($dll)) { throw "CUDA manifest does not match actual imports: $dll" }
}

foreach ($file in @('README.md','README.en.md','LICENSE','NOTICE.md','DISTRIBUTION-TERMS.md')) {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot $file) -Destination $stage
}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'docs/SOURCE-AND-LICENSES.md') -Destination (Join-Path $stage 'SOURCE-AND-LICENSES.md')
$licenseRoot = Join-Path $stage 'ThirdPartyLicenses'
function Copy-Notice([string]$Source, [string]$Destination) {
    New-Item -ItemType Directory -Path (Split-Path $Destination -Parent) -Force | Out-Null
    Copy-Item -LiteralPath $Source -Destination $Destination
}
$juceNotices = @(
    'LICENSE.md', 'modules/juce_audio_processors_headless/format_types/VST3_SDK/LICENSE.txt',
    'modules/juce_core/zip/zlib/README', 'modules/juce_graphics/image_formats/jpglib/README',
    'modules/juce_graphics/image_formats/pnglib/LICENSE', 'modules/juce_graphics/fonts/harfbuzz/COPYING',
    'modules/juce_graphics/unicode/sheenbidi/LICENSE'
)
foreach ($file in $juceNotices) {
    Copy-Notice (Join-Path $JuceSource $file) (Join-Path $licenseRoot "JUCE/$file")
}
$engineNotices = @(
    'LICENSE', 'external/cJSON/LICENSE', 'external/ggml/LICENSE', 'external/libyaml/License',
    'external/sentencepiece/LICENSE', 'external/sentencepiece/third_party/absl/LICENSE',
    'external/sentencepiece/third_party/darts_clone/LICENSE',
    'external/sentencepiece/third_party/esaxx/LICENSE',
    'external/sentencepiece/third_party/protobuf-lite/LICENSE', 'external/utf8proc/LICENSE.md'
)
foreach ($file in $engineNotices) {
    Copy-Notice (Join-Path $AudioCppSource $file) (Join-Path $licenseRoot "audio.cpp/$file")
}
Copy-Notice (Join-Path $PSScriptRoot 'docs/AUDIOCPP-ATTRIBUTION.txt') (Join-Path $licenseRoot 'audio.cpp/ATTRIBUTION.txt')
Copy-Notice (Join-Path $PSScriptRoot 'docs/LLAMA-CPP-LICENSE.txt') (Join-Path $licenseRoot 'audio.cpp/llama.cpp/LICENSE.txt')
Copy-Notice (Join-Path $PSScriptRoot 'docs/MICROSOFT-REDIST.md') (Join-Path $licenseRoot 'Microsoft/REDIST.md')
Copy-Notice $CudaLicense (Join-Path $licenseRoot 'CUDA/NVIDIA-CUDA-12.9.1-EULA.pdf')
$inventory = @('CUDA 12.9.1 EULA Attachment A (section 2.6)', '') + @(
    foreach ($dll in $cudaFiles.Keys) {
        $file = Get-Item -LiteralPath (Join-Path $bin $dll)
        "$dll | $($cudaFiles[$dll]) | $($file.Length) bytes | SHA-256 $((Get-FileHash $file.FullName).Hash)"
    }
)
$inventory | Set-Content -Encoding utf8 (Join-Path $licenseRoot 'CUDA/INVENTORY.txt')
$dependencies | Set-Content -Encoding utf8 (Join-Path $stage 'DEPENDENCIES.txt')
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($stage,$zip,[IO.Compression.CompressionLevel]::Optimal,$false)
if ((Get-Item -LiteralPath $zip).Length -ge 2GB) { throw 'GitHub Release asset must be smaller than 2 GiB.' }
(Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant() + '  ' + (Split-Path $zip -Leaf) |
    Set-Content -Encoding ascii -LiteralPath $checksum
Get-Item -LiteralPath $zip,$checksum
