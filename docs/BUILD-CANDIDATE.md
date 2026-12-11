# Build recipe for the private Windows candidate

Build host: MSVC 19.44 x64, CMake 3.31, Ninja, CUDA Toolkit 12.9 Update 1. Use the sources supplied in the corresponding-source archive. Substitute your source and Toolkit locations for the variables below.

Invoke the CMake engine build with the archived audio.cpp checkout as the source and build-engine-public inside the AI Jam source as the build directory. Configure in a VS x64 developer shell:

    cmake -S <audio.cpp> -B build-engine-public -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CUDA_COMPILER=<CUDA>/bin/nvcc.exe -DCUDAToolkit_ROOT=<CUDA> "-DCMAKE_CUDA_ARCHITECTURES=75-real;86-real;89-real;120-real" -DENGINE_ENABLE_CUDA=ON "-DCMAKE_CXX_FLAGS=/DWIN32 /D_WINDOWS /EHsc /utf-8" -DENGINE_ENABLE_NATIVE_CPU=OFF -DGGML_NATIVE=OFF -DGGML_AVX=OFF -DGGML_AVX2=OFF -DGGML_BMI2=OFF -DGGML_FMA=OFF -DGGML_F16C=OFF -DGGML_SSE42=OFF -DGGML_CUDA_CUDNN_CONV2D=OFF -DGGML_CUDA_CUDNN_CONV3D=OFF -DAUDIOCPP_BUILD_C_API=ON -DAUDIOCPP_MAGENTA_LIVE_EVENTS_ONLY=ON -DENGINE_BUILD_TESTS=OFF -DENGINE_BUILD_MODEL_TESTS=OFF -DGGML_CCACHE=OFF
    cmake --build build-engine-public --target audiocpp

The archived audio.cpp source includes the patch under patches/. When starting from the pinned upstream checkout, apply the patch before configuring.

The pinned upstream CMake normalises 120 to 120a for this toolkit. Configure the app with build-engine-public/bin (DLL and import library), the archived JUCE checkout, and a static MSVC CRT for AI Jam and its plugin so the host can load the VST3 module without a centrally installed MSVC CRT.

    cmake -S . -B build-app-public -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded -DFETCHCONTENT_SOURCE_DIR_JUCE=<JUCE> -DAUDIOCPP_SOURCE=<audio.cpp> -DAUDIOCPP_BIN=<engine-bin>
    cmake --build build-app-public --target AIJam AIJamPlugin_VST3

Download the PDF from the [NVIDIA CUDA 12.9 Update 1 EULA](https://docs.nvidia.com/cuda/archive/12.9.1/eula/index.html). Then use a PowerShell process with the VS developer environment:

    ./prepare-release.ps1 -UseExistingBuild -IncludeCudaRuntime -AudioCppSource <audio.cpp> -JuceSource <JUCE> -VCRedistRoot <VS-x64-REDIST> -CudaLicense <path-to-downloaded-NVIDIA-CUDA-12.9.1-EULA.pdf>

This recipe is for private validation. See SOURCE-AND-LICENSES.md for the conditions that must be resolved before public distribution.
