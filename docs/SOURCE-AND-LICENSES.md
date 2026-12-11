# Windows VST3 binary licensing

## AI Jam and JUCE

The AI Jam-owned binary is available for use at no charge under LICENSE. The VST3 binary distribution uses the JUCE 8 Starter licence for JUCE 8.0.12. The original `v0.1.0` source tag carries its own AGPLv3 grant. Rights previously granted under that tag continue to apply.

## Source publication

For the current tree, LICENSE covers the VST3 binary. The owner can make the AI Jam source available for inspection on GitHub. Public visibility also allows viewing and forking through GitHub under its Terms of Service. Additional permissions such as modifying or redistributing new AI Jam-owned code outside GitHub require a source licence from the rights holder. A permissive source licence is a viable option if the rights holder elects to grant those permissions. It can cover AI Jam-owned code while leaving third-party terms intact. [GitHub Terms §D.5](https://docs.github.com/en/site-policy/github-terms/github-terms-of-service#5-license-grant-to-other-users)

The tree contains AI Jam code and build instructions, an audio.cpp patch governed by the upstream Apache-2.0 terms for affected code, and third-party notices. Build scripts fetch dependencies separately. Publish the source tree and its notices without checking in the JUCE framework, ASIO SDK, vendor SDKs, models, runtime binaries or development logs.

JUCE 8 EULA §§1.2 and 1.2.1 provide the free perpetual Starter tier. For an individual, the USD 20,000 limit considers income and funding derived from use of JUCE in the preceding 12 months, including indirect income, donations and sponsorship. §§1.5–1.7 require the owner to cover the developers with the appropriate seats. §§1.9–1.11 govern distribution of their finished product. §§1.13–1.15 address incompatible tier combinations, threshold changes and coverage of JUCE 8 point releases. §1.17 restricts standalone distribution of the framework, and §2.9 requires preserving its notices. No development seat is needed merely to run the finished VST3 effect. [JUCE 8 EULA](https://juce.com/legal/juce-8-licence/)

## NVIDIA runtime

| Packaged Windows DLL | Attachment A §2.6 component |
| --- | --- |
| `cudart64_12.dll` | CUDA Runtime, `cudart.dll` |
| `cublas64_12.dll` | CUDA BLAS, `cublas.dll` |
| `cublasLt64_12.dll` | CUDA BLAS, `cublasLt.dll` |

Attachment A expressly covers version- and architecture-specific filenames. §1.1.1 authorizes distribution of identified SDK parts as object code within an application. AI Jam provides live accompaniment, plugin routing and recording beyond the SDK libraries. Its app-local library copies are for use by AI Jam only. §1.1.2(3) concerns distribution of modified or derivative NVIDIA SDK sample source. This package contains no such source. §1.1.2(4) excludes internal developer tools unless identified as redistributable. §1.1.2(5) requires compatible downstream terms and protection of user privacy, security and rights. §1.1.2(6) separately requires the distributor to enforce those terms and report known or suspected noncompliance in writing to NVIDIA. The restrictions in §1.2 and the export provisions in §1.7 also apply. The included full EULA contains the toolkit third-party notices, including the cuBLAS attribution. The NVIDIA display driver is installed separately. [CUDA EULA](https://docs.nvidia.com/cuda/archive/12.9.1/eula/index.html) · [NVIDIA 12.9.1 component manifest](https://developer.download.nvidia.com/compute/cuda/redist/redistrib_12.9.1.json)

## Linked components and scope

- The VST3 target is compiled with `JUCE_ASIO=0`; the Steinberg VST3 SDK is MIT. Linked JUCE third-party components include HarfBuzz, SheenBidi, Independent JPEG Group JPEG, libpng and zlib. See their upstream texts.
- audio.cpp is Apache-2.0. The custom configuration selects Magenta RealTime 3. The actual link includes audio.cpp's built-in Silero and MarbleNet VAD loaders as well. It contains no VAD weights or LFM calibration data. The engine and its static dependencies include ggml (MIT), cJSON (MIT), libyaml (MIT), the llama tokenizer (llama.cpp, MIT), and utf8proc (MIT with Unicode data terms). SentencePiece and Abseil use Apache-2.0, Darts-clone and protobuf-lite use BSD-3-Clause, and esaxx uses MIT. Notices for embedded FFT, llamafile and CUDA kernel code are preserved in the distribution. These permissions do not require releasing the AI Jam application source. The ZIP omits model weights, developer tools, example source and server frontends. [Silero reference project](https://github.com/snakers4/silero-vad/blob/master/LICENSE) · [MarbleNet reference project](https://docs.nvidia.com/nemo-framework/user-guide/latest/nemotoolkit/asr/speech_classification/models.html)
- The app-local Microsoft DLLs are redistributed under the publisher's applicable Visual Studio terms and REDIST list. The Microsoft runtime notice lists the DLLs and their origins.

The maintainer checklist records eligibility and validation conditions before any upload.
