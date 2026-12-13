# Windows builds

For the manual GitHub Actions build and promotion steps, see [Releasing](RELEASING.md). For a local build, use the Visual Studio 2022 x64 developer shell with the C++ tools, Windows SDK, CMake 3.24 or newer, Ninja, Git and CUDA 12.9 Update 1. From the project root:

```powershell
.\build.ps1 -Target VST3
.\build.ps1 -Target Standalone
```

Use `-Target Both` to build both. The VST3 target does not require the Standalone executable. The script checks out the pinned audio.cpp revision and applies all three patches, builds the engine and configures JUCE 8.0.12. A fresh build fetches source dependencies. The default GPU target is SM120. For another development GPU, pass its architecture via `-CudaArchitectures`. Running the build requires the matching CUDA runtime DLLs and NVIDIA driver.

Rerun the same command to build incrementally. Existing CMake build directories retain their generator. Use `-EngineBuild` or `-AppBuild` to choose different directories. To rebuild only the app or plugin with an existing engine, pass its matching source directory and Release bin directory:

```powershell
.\build.ps1 -Target VST3 -AudioCppSource $audioCpp -EngineBin $engineBin
```

Use an engine with all three AI Jam patches. Configuration rejects a DLL without the live-controls and UTF-8 model exports, and the script refreshes the bundle's DLLs after each build. You can also pass an existing JUCE 8.0.12 checkout via `-JuceSource`.

## Stage a VST3 release candidate

```powershell
.\build.ps1 -Target VST3 -Portable
.\prepare-release.ps1 `
  -Vst3Bundle 'build-app-public/AIJamPlugin_artefacts/Release/VST3/AI Jam.vst3' `
  -EngineBuild build-engine-public -AudioCppSource deps/audio.cpp `
  -JuceSource build-app-public/_deps/juce-src -VCRedistRoot $redist `
  -CudaLicense $cudaEula -OutputDirectory $output
```

`-Portable` uses SM75/86/89/120, the MRT3 engine with all three patches, non-native CPU settings, no cuDNN and the static MSVC runtime for the VST3. Pass the x64 REDIST root from the active Visual Studio 2022 installation, the official `NVIDIA-CUDA-12.9.1-EULA.pdf` and a fresh output directory. Use the actual paths if you override any build or dependency directory.

The packaging script checks the engine configuration, VST3/engine DLL hash, recursive PE imports and redistribution files. It produces the VST3 ZIP and `SHA256SUMS.txt`. See the [release checklist](RELEASING.md) for validation and publication.
