# Corresponding source and redistribution status

**Private validation only. Public distribution is on hold.**

- AI Jam is prepared as AGPL-3.0-only. Preserve the exact edited source, build and packaging scripts, and the dependency source snapshots for the delivered binaries. If approved for public release, put the corresponding-source archive and its SHA-256 next to the VST3 binary asset in the same GitHub Release, with equivalent access and a clear link. Preserve notices and verify source ownership before publishing.
- JUCE 8.0.12 is used via its AGPLv3 option. The standalone build uses the GPLv3 option for the JUCE-bundled ASIO SDK and stays private. The VST3 target excludes the ASIO SDK. VST3 SDK 3.8 uses MIT. Review the copies of the upstream licenses and third-party notices. audio.cpp (df0646611218c71a6684fceaf0e8408b7d46deb4) is Apache-2.0; its vendored components carry their own terms.
- The NVIDIA Toolkit 12.9 Update 1 EULA §1.1.2, §1.2 and Attachment A (§2.6) govern the CUDA files. Attachment A lists eligible runtime libraries, while the agreement limits distribution and bars making the SDK subject to reciprocal open-source terms. AGPLv3 §§1, 6, 12 and 13 govern corresponding source, conflicting obligations and combination with GPLv3 code. No CUDA linking exception, separate permission or defensible System Library basis has been established for this combination. Obtain a documented compatible licensing basis for all covered components before conveying the bundles. Copying DLLs beside the product or adding attribution does not resolve it.
- The Microsoft Visual C++ DLLs are sourced from the installed Visual Studio x64 REDIST folders. App-local distribution is subject to the applicable Visual Studio license, REDIST list and rights of the distributor.
- Google Magenta RealTime 3 and the Q8/F16 GGUF conversion are listed as CC BY 4.0 by their publishers and carry upstream terms. The package contains no weights; users obtain weights directly from the publisher. Use the publisher's SHA-256 to verify downloads when needed.

References:
- https://github.com/juce-framework/JUCE/blob/8.0.12/LICENSE.md
- https://github.com/juce-framework/JUCE/blob/8.0.12/modules/juce_audio_devices/native/asio/LICENSE.txt
- https://github.com/steinbergmedia/vst3sdk/blob/v3.8.0_build_66/LICENSE.txt
- https://github.com/0xShug0/audio.cpp/blob/df0646611218c71a6684fceaf0e8408b7d46deb4/LICENSE
- https://www.gnu.org/licenses/agpl-3.0.html
- https://docs.nvidia.com/cuda/archive/12.9.1/eula/index.html
- https://learn.microsoft.com/en-us/cpp/windows/redistributing-visual-cpp-files
- https://huggingface.co/google/magenta-realtime-3
- https://huggingface.co/audio-cpp/Magenta-RealTime-3-GGUF
