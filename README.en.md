# AI Jam — Windows VST3

AI Jam is a free VST3 audio effect that generates accompaniment as you play. Feed it audio from a guitar, keyboard, or virtual instrument. Inference runs locally on your PC.

[日本語](README.md) · [SYNCROOM routing (日本語)](README.md#syncroomで一緒に演奏する)

The Windows ZIP is unsigned. Verify the official release and SHA-256 before using it.

## 1. What you need

- **Windows 11 x64** and a 64-bit DAW or live host that supports VST3 effects.
- **NVIDIA GeForce RTX 20/30/40/50-series GPU**. Use **driver 576.57 or later** as a starting point. The ZIP includes GPU code for these series. Hardware tests were run on an RTX 5070. Model fit and real-time performance depend on your GPU. [NVIDIA driver information](https://docs.nvidia.com/cuda/archive/12.9.1/cuda-toolkit-release-notes/index.html#cuda-driver)
- **Free disk space** for the extracted ZIP and model. The Q8 model is about 3.6 GB and F16 about 5.7 GB. The ZIP includes the CUDA and Microsoft runtimes it uses. Visual Studio, CMake, Python, and the CUDA Toolkit are unnecessary. [Model publisher](https://huggingface.co/audio-cpp/Magenta-RealTime-3-GGUF)

## 2. Install the effect and get a model

1. Download the Windows **VST3** ZIP from GitHub **Releases**. You can verify it against `SHA256SUMS.txt` from the same release. Review the [distribution terms](DISTRIBUTION-TERMS.md), then extract the entire ZIP.
2. Close your host and copy the **entire `AI Jam.vst3` folder** into `C:\Program Files\Common Files\VST3`. Windows may require administrator permission. When updating, replace the old bundle as a unit. Open the host and rescan VST3 plugins.
3. Open the [Hugging Face model files](https://huggingface.co/audio-cpp/Magenta-RealTime-3-GGUF/tree/main) and review the publisher’s terms. Start with **Q8 (about 3.6 GB)**. Open `magenta-rt3-base-q8_0.gguf` and use the download button on its file page. For **F16 (about 5.7 GB)**, choose `magenta-rt3-base-f16.gguf` instead. You only need one file.
4. Keep the downloaded `.gguf` in a folder you will continue to use. In the steps below, click **Browse…** in AI Jam and select that file. The ZIP contains no model weights.

## 3. Hear your first accompaniment

1. Choose your audio interface in the host and start at **44.1 kHz or 48 kHz** with your usual buffer size. Increase the buffer if you hear dropouts or see late audio in the diagnostics.
2. Insert AI Jam as an effect on an audio track with instrument input monitoring enabled, or **after a virtual instrument’s audio output**. You can also play a recorded guitar clip in real time to test the effect.
3. Open the editor and use **Browse…** next to `GGUF model` to select the file you downloaded. Pick a **Style**. Only **Drums** is on by default. Enable **Bass** or **Other** if you want those parts. Start with a low **AI level**. Raise **Dry level** to hear your instrument through the same track. If you already hear it through a separate path, keep **Dry level at 0**.
4. Click **Start session**. At **Waiting for input**, play your instrument or start playback. **Live / CUDA** and audible accompaniment confirm that the effect is working. A longer pause returns the effect to waiting, and new input resumes accompaniment automatically.

Send AI Jam’s output to your monitor or master, keeping it out of the effect’s own input. For SYNCROOM, see the [signal routing guide in the Japanese README](README.md#syncroomで一緒に演奏する).

## Controls

| Control | What it does |
|---|---|
| **GGUF model** | Select the Q8 or F16 model file. |
| **Style / Style prompt** | Pick a preset or describe the feel and instrumentation you want. |
| **AI parts** | Select Bass, Drums, or Other. New settings start with **Drums only**. Turn them all off for automatic part selection. |
| **AI level / Dry level** | Set the accompaniment and original input levels independently. |
| **Timing trim** | Fine-tune playback timing. Negative values play the accompaniment earlier, positive values later. |

AI parts and the five generation controls in Advanced can be changed while playing. They condition generation; they do not mute individual stems. Sensitivity can also be adjusted while playing or waiting for input. Stop the session before changing Style prompt or Timing trim. These controls work the same way in the experimental standalone build from source.

| Control | What it does |
|---|---|
| **Style guidance** | Sets how strongly the style prompt influences the accompaniment. |
| **Audio guidance** | Sets how strongly your input influences the accompaniment. |
| **Role guidance** | Sets how strongly the selected AI parts influence the accompaniment. |
| **Temperature** | Controls variation. Higher values can produce more variation. |
| **Top-K** | Limits the pool of choices at each generation step. Lower values narrow the pool. |
| **Sensitivity** | Controls how readily AI Jam detects playing, from 0 to 100 (default 50). Raise it for quiet input or lower it to reduce triggering from speech and room noise. |
| **Reset** | Restores the default Advanced settings. |

## Playing with AI Jam

The accompaniment can be erratic or sit off the beat when you first start playing. Keep playing confidently at your intended beat and tempo so the AI has a chance to follow. The same applies if you change your playing style or tempo mid-performance. To change the on-screen **Style** preset, stop the session first.

**Press Stop session after each performance.** A session left waiting for input can start generating again when a microphone picks up conversation.

## Troubleshooting

| Symptom | What to check first |
|---|---|
| AI Jam is missing from the list | Check that the host is 64-bit, the complete `AI Jam.vst3` folder is in its scan path, and the rescan has finished. Look under audio effects. |
| The model is missing | Select a fully downloaded `.gguf` with **Browse…**. Reselect it if an existing host project saved an outdated path. |
| Waiting or silent | Check that the track carries audio, then check input monitoring, effect bypass, **AI level**, and output routing. Offline rendering does not generate accompaniment. If **Host audio paused** appears, resume the host’s audio processing and click **Start session** again. |
| CUDA error or audio dropouts | Check the driver and GPU and try Q8. If **Gaps** or **Late** increase, try a larger host buffer. If the problem persists, include **Copy diagnostics**, the host name, and GPU in your report. |

## What has been tested

The repository also contains source code for an experimental standalone version. Only the VST3 binary is officially distributed. Building or distributing the standalone version requires compliance with the applicable AI Jam, JUCE, Steinberg ASIO and NVIDIA CUDA licence terms.

On Windows 11 x64 with an RTX 5070, Q8 generated accompaniment in a dedicated VST3 test host, and the memory-fix VST3 loaded successfully. The corrected shared engine also ran continuously for about three minutes in Standalone with F16. End-to-end tests of the corrected build in SONAR and Gig Performer / SYNCROOM, and hardware tests on other GPU series, remain pending.

## Licensing

The AI Jam Windows VST3 binary is free to use. This distribution uses JUCE 8.0.12 under the JUCE 8 Starter terms. The bundled CUDA runtime is subject to NVIDIA's terms. The licence for AI Jam-owned code, third-party credits and runtime conditions are in their respective documents. [LICENSE](LICENSE) · [NOTICE](NOTICE.md) · [Distribution terms](DISTRIBUTION-TERMS.md)
