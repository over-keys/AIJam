# Windows quick start

Windows 11 x64 and an NVIDIA RTX 20/30/40/50-series GPU with a current NVIDIA driver are required. Use Windows driver 576.57 or later for the CUDA 12.9 Update 1 candidate. The ZIP includes the CUDA and Microsoft runtime DLLs used by AI Jam. Visual Studio, CMake, Python and the CUDA Toolkit are not required. GPU architecture coverage does not guarantee real-time performance or sufficient VRAM. Start with Q8. This is an unsigned private validation candidate.

## First run (both editions)

1. Extract the entire ZIP. Do not run from inside the ZIP.
2. Read NOTICE.md and the model license/terms at the upstream model page.
3. Open the [Hugging Face model files](https://huggingface.co/audio-cpp/Magenta-RealTime-3-GGUF/tree/main) and review the publisher’s terms. Start with **Q8 (about 3.6 GB)**. Open `magenta-rt3-base-q8_0.gguf` and use the download button on its file page. For **F16 (about 5.7 GB)**, choose `magenta-rt3-base-f16.gguf` instead. You only need one file.
4. Standalone: launch `AI Jam.exe`. VST3: copy the entire `AI Jam.vst3` bundle to your VST3 folder (usually `C:\Program Files\Common Files\VST3`; administrator access may be required). Rescan the host. Do not move the internal binary or DLLs out of the bundle.
5. Click **Browse…** and select the fully downloaded `.gguf` file. In Standalone, set your ASIO device in Audio & model. Start at 44.1 kHz or 48 kHz with your usual buffer size. Increase the buffer if you hear dropouts or see late audio.
6. Select a Style, set AI level low, then Start session. New settings start with Drums only. Begin playing after the status shows Waiting for input. Use headphones, and increase levels carefully.

## Controls

Style prompt is editable. Save a named user style to show it above the built-in styles; select Delete to remove your own styles. Advanced opens generation controls. A reasonable starting point is the upstream defaults; for a human-led rhythm section, try Style 2.0, Audio 0.8, Role 4.0, Temperature 0.8 and Top-K 20, but these are unvalidated trial settings, not optimized values. Stop before changing the generation settings. Sensitivity (default 50) adjusts how readily quiet input starts accompaniment.

A short break continues the accompaniment; four seconds of quiet input triggers a short fade and resets the stream. The default Sensitivity corresponds to a -60 dBFS RMS threshold. Check input gain and Sensitivity if the session stays waiting. To record a standalone mix, use Record mix. This records the instrument input plus the generated accompaniment regardless of the input monitor setting.

Press Stop session after playing. A session waiting for input can respond to conversation.

## Troubleshooting

- Model not selected: use Browse. Check the actual file is GGUF, not a partial download.
- Missing DLL or CUDA error: check DEPENDENCIES.txt, the driver and VC++ runtime. Keep the bundle intact. The preview is not code-signed; verify the publisher and SHA-256 before running it.
- Gaps or Late increasing: use Q8, close other GPU-heavy apps and check compute time. Try a different ASIO buffer if needed; do not assume timing trim fixes bar alignment.
- Wrong instruments or unstable musical style: try generation settings individually. Role conditioning is not strict source separation.
- Long sessions: live waveform events are consumed as they arrive. Model weights remain loaded until Unload model or exit.
