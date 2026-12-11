# Build and stage the Windows VST3 ZIP

Use the x64 developer shell from a licensed Visual Studio Community 2022 installation, together with CMake, Git, CUDA 12.9 Update 1 and JUCE 8.0.12. Use that Community installation's x64 REDIST files for packaging.

1. Check out audio.cpp at `df0646611218c71a6684fceaf0e8408b7d46deb4`. Apply `patches/audio.cpp-mrt3-live-events-only.patch` followed by `patches/audio.cpp-mrt3-live-controls.patch`, or verify both are already applied. Rebuild the engine and VST3 together (the new plugin requires the added C API). Configure an isolated engine build of the `audiocpp` target in Release.

```powershell
cmake -S $audioCpp -B $engine -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DENGINE_ENABLE_CUDA=ON '-DCMAKE_CUDA_ARCHITECTURES=75-real;86-real;89-real;120-real' `
  -DAUDIOCPP_BUILD_C_API=ON -DAUDIOCPP_MAGENTA_LIVE_EVENTS_ONLY=ON `
  -DAUDIOCPP_MODEL_SET=custom -DAUDIOCPP_MODELS=magenta_realtime_3 `
  -DENGINE_ENABLE_NATIVE_CPU=OFF -DGGML_NATIVE=OFF -DGGML_AVX=OFF -DGGML_AVX2=OFF `
  -DGGML_FMA=OFF -DGGML_F16C=OFF -DGGML_BMI2=OFF -DGGML_SSE42=OFF `
  -DGGML_CUDA_CUDNN_CONV2D=OFF -DGGML_CUDA_CUDNN_CONV3D=OFF `
  '-DCMAKE_CXX_FLAGS=/DWIN32 /D_WINDOWS /EHsc /utf-8'
cmake --build $engine --target audiocpp
```

2. Configure AI Jam with `-DAUDIOCPP_SOURCE=$audioCpp`, `-DAUDIOCPP_BIN=$engine/bin`, `-DCMAKE_BUILD_TYPE=Release`, and `-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded`. Build target `AIJamPlugin_VST3`.
3. Supply the official `NVIDIA-CUDA-12.9.1-EULA.pdf`, the actual engine and VST3 build paths, the JUCE and audio.cpp checkouts, and the Visual Studio x64 REDIST directory containing the VC143 CRT and OpenMP folders.

```powershell
.\prepare-release.ps1 -Vst3Bundle $bundle -EngineBuild $engine -AudioCppSource $audioCpp `
  -JuceSource $juce -VCRedistRoot $redist -CudaLicense $cudaEula -OutputDirectory $output
```

The script stages the VST3 bundle, checks the CUDA compiler and selected engine settings, resolves PE imports recursively, includes the identified runtime and licence files, and writes the ZIP and checksum. Review dynamic loads and licence scope before distributing it. See [RELEASING.md](RELEASING.md).
