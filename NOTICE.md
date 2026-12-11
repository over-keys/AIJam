# AI Jam licensing and attribution

AI Jam source is prepared for release under GNU AGPL v3.0 only; see `LICENSE`.
The project owner must confirm the right to release all included code before publishing.

AI Jam is an independent project, not an official Google, NVIDIA, Steinberg,
Yamaha or Gig Performer product. The inference engine and the model are separate projects.

- [audio.cpp](https://github.com/0xShug0/audio.cpp), pinned commit `df0646611218c71a6684fceaf0e8408b7d46deb4`, Apache-2.0, copyright ShugoAI LLC. Its vendored dependencies have their own notices.
- [JUCE 8.0.12](https://github.com/juce-framework/JUCE/blob/8.0.12/LICENSE.md): AGPLv3 or commercial terms. For this source release, the open-source route is intended.
- ASIO SDK bundled with JUCE: GPLv3 or Steinberg proprietary license. The GPLv3 route is intended. VST3 SDK in this JUCE version: MIT. See JUCE's dependency notices.
- [Google Magenta RealTime 3](https://huggingface.co/google/magenta-realtime-3), converted [GGUF weights](https://huggingface.co/audio-cpp/Magenta-RealTime-3-GGUF): separate model license and upstream usage terms; consult both before download/use. No weights are included here.
- CUDA Toolkit and redistributable runtime: NVIDIA license, not AGPL. See [CUDA 12.9 EULA](https://docs.nvidia.com/cuda/archive/12.9.0/eula/index.html), particularly sections 1.2 and 2.6. No NVIDIA binaries are included in the source distribution. Whether the combined binary can be distributed under the selected JUCE/ASIO license route requires separate review; do not infer permission from the redistributable DLL list alone.
- Microsoft Visual C++ redistributable: Microsoft license. Obtain from Microsoft; not included in the source distribution.

See `docs/RELEASING.md` for release gates. Retain the exact source and all required notices for every distributed binary.
