# AI Jam — Windows VST3

AI Jam is a free VST3 audio effect that generates accompaniment as you play. Feed it audio from a guitar, keyboard, or virtual instrument. Inference runs locally on your PC.

[日本語](README.md) · [SYNCROOM routing (日本語)](README.md#syncroomで一緒に演奏する)

The Windows ZIP is unsigned. Verify the official release and SHA-256 before using it.

## 1. What you need

- **Windows 11 x64** and a 64-bit DAW or live host that supports VST3 effects.
- **NVIDIA GeForce RTX 20/30/40/50-series GPU**. Use **driver 576.57 or later** as a starting point. The ZIP includes GPU code for these series. We tested v0.2.0 on an RTX 5070. Model fit and real-time performance depend on your GPU. [NVIDIA driver information](https://docs.nvidia.com/cuda/archive/12.9.1/cuda-toolkit-release-notes/index.html#cuda-driver)
- **Free disk space** for the extracted ZIP and model. The Q8 model is about 3.6 GB and F16 about 5.7 GB. The ZIP includes the CUDA and Microsoft runtimes it uses. Visual Studio, CMake, Python, and the CUDA Toolkit are unnecessary. [Model publisher](https://huggingface.co/audio-cpp/Magenta-RealTime-3-GGUF)

## 2. Install the effect and get a model

1. Download the Windows **VST3** ZIP from GitHub **Releases**. You can verify it against `SHA256SUMS.txt` from the same release. Review the [distribution terms](DISTRIBUTION-TERMS.md), then extract the entire ZIP.
2. Close your host and copy the **entire `AI Jam.vst3` folder** into `C:\Program Files\Common Files\VST3`. Windows may require administrator permission. When updating, replace the old bundle as a unit. Open the host and rescan VST3 plugins.
3. Open the [Hugging Face model files](https://huggingface.co/audio-cpp/Magenta-RealTime-3-GGUF/tree/main) and review the publisher’s terms. Start with **Q8 (about 3.6 GB)**. Open `magenta-rt3-base-q8_0.gguf` and use the download button on its file page. For **F16 (about 5.7 GB)**, choose `magenta-rt3-base-f16.gguf` instead. You only need one file.
4. Keep the downloaded `.gguf` in a folder you will continue to use. In the steps below, click **Model → Browse…** in AI Jam and select that file. The ZIP contains no model weights.

## 3. Hear your first accompaniment

1. Choose your audio interface in the host and start at **44.1 kHz or 48 kHz** with your usual buffer size. For dropouts, check the load indicator below before changing the buffer.
2. Insert AI Jam as an effect on an audio track with instrument input monitoring enabled, or **after a virtual instrument’s audio output**. You can also play a recorded guitar clip in real time to test the effect.
3. Select the file under **Model → Browse…**. Pick a **Style** or enter a **Prompt**. Only **Drums** is on initially.
4. Start with **AI accompaniment** low. If you already monitor your instrument through another path, leave **Original input** muted. To monitor it here, click the speaker icon to unmute.
5. Click **Start**. At **Waiting**, play your instrument or start playback. **Live** and audible accompaniment confirm that the effect is working. A longer pause returns the effect to waiting, and new input resumes accompaniment automatically.

Send AI Jam’s output to your monitor or master, keeping it out of the effect’s own input. For SYNCROOM, see the [signal routing guide in the Japanese README](README.md#syncroomで一緒に演奏する).

## Controls

| Control | What it does |
|---|---|
| **Appearance** | Select the sun next to AI Jam for light mode or the moon for dark mode. New VST3 and Standalone windows use the last appearance saved on this device. |
| **Model** | Select the Q8 or F16 model file in the top right. |
| **Style / Prompt** | Pick a preset or describe the feel and instrumentation you want. Use the arrows in the prompt field to expand or collapse it. |
| **Parts** | Select Bass, Drums, or Other. New settings start with **Drums only**. Turn them all off for automatic part selection. |
| **IN / AI** | Check **IN** before pressing **Start** to see whether audio is reaching AI Jam. Drag the blue line on **IN** in either view to adjust sensitivity. Double-click the line to reset to −60 dBFS. The threshold appears in dBFS as you drag. Use the button at the right of the meters to toggle the display and peak measurement. Volume and recording are unaffected. |
| **AI accompaniment / Original input** | Set the accompaniment and original input levels independently. |
| **Parameters → Trim** | Fine-tune playback timing. Negative values play the accompaniment earlier, positive values later. |

Press **Esc** to collapse the expanded prompt or close Model or Diagnostics. Your prompt is preserved.

**Start** opens **Parameters**. While waiting or playing, you can adjust Parts and all seven knobs other than Trim. Parts guide upcoming generation. Click **Auto** again to recall the last manual selection, even after closing the editor or reopening a project saved in Auto. Press **Stop** before changing Style, Prompt, Model or Trim.

Use **Save** to name a preset. **Delete** removes user presets. Each preset stores just the name and prompt. Built-in styles are protected.

Click either speaker icon to mute that channel. Both levels start at **0.80**. Only **Original input** starts muted. Muting pins the fader at **0.00** while generation continues. Unmuting restores the previous level or the latest level set by the DAW.

| Control | What it does |
|---|---|
| **Style guidance** | Sets how strongly the style prompt influences the accompaniment. |
| **Audio guidance** | Sets how strongly your input influences the accompaniment. |
| **Role guidance** | Sets how strongly the selected AI parts influence the accompaniment. |
| **Temperature** | Controls variation. Higher values can produce more variation. |
| **Top-K** | Limits the pool of choices at each generation step. Lower values narrow the pool. |
| **Sensitivity** | Sets the detection threshold from −80 to −20 dBFS (default −60 dBFS). Turn left to ignore room noise or right to pick up quieter playing. |
| **Silence** | Keep playing for 1.0–10.0 seconds after input falls below the threshold (0.1-second steps, default 4.0), then fade out over 200 ms. Use a short hold for practice or a longer one for rests. |
| **Reset** | One click resets enabled knobs. Parts, mix levels and any locked Trim value are preserved. |

**Setting sensitivity**  Open **Parameters** with the meters on to check your input before pressing **Start**. Drag the line right to ignore quieter sounds or left to pick them up. Adjust the knob so the green dot below it stays dark for room noise and lights up for the softest notes you want to detect. The bars show peaks. Detection uses 40 ms RMS windows, so a brief peak can cross the line without lighting the dot.

## DAW automation (VST3)

All 15 parameters work with the editor closed.

- Turn **Start / Stop** on to start and off to stop. Choose a model and a prompt first. Allow time for the model to load before playing.
- Adjust **AI level**, **Input level**, **AI mute** and **Input mute** independently.
- **Bass**, **Drums** and **Other** guide upcoming generation. Turning all three off selects **Auto**. Use **AI mute** to silence the accompaniment.
- **Style guidance**, **Audio guidance**, **Role guidance**, **Temperature**, **Top-K**, **Input sensitivity** and **Silence timeout** correspond to the seven live knobs.

Saved plugin settings from v0.2.7 and earlier retain their thresholds. If your DAW or controller sends normalized **Input sensitivity** positions below 50%, check those assignments after upgrading. The previous minimum of −40 dBFS is now at 25%.

Projects open stopped. The session runs independently of the DAW transport and starts when the host sends an On value for **Start / Stop**. Starting, stopping and changing generation settings are not sample-accurate.

## Standalone (experimental)

[Build from source](docs/BUILD-CANDIDATE.md) with `./build.ps1 -Target Standalone`. The playing controls and saved styles are shared with the VST3. Select **Audio** while stopped, choose a mono or stereo input, stereo output and 44.1 or 48 kHz, then click **Done**. Standalone compensates for the device's reported input and output latency.

While waiting or playing, **Record mix** records the original instrument and the level-adjusted accompaniment to a stereo float WAV in Music/AI Jam. **Original input** only controls monitoring. Muting it keeps your instrument in the recording. Muting **AI accompaniment** also mutes it in the recording. **Stop recording** ends the take and leaves the session running. The device name returns about three seconds after saving. **Show file** still reveals the last saved WAV.

## Playing with AI Jam

The accompaniment can be erratic or sit off the beat when you first start playing. Keep playing confidently at your intended beat and tempo so the AI has a chance to follow. The same applies if you change your playing style or tempo mid-performance. To change the on-screen **Style** preset, stop the session first.

**Press Stop after each performance.** A session left waiting for input can start generating again when a microphone picks up conversation.

## Reading the live load indicator

Starting in v0.2.0, **Stable 40%** means generating 40 ms of accompaniment takes an average of 16 ms. The percentage measures time spent per step. It differs from overall GPU utilization. The mean and 95th percentile (P95) use up to 128 recent generation steps.

| Indicator | What to do |
|---|---|
| **Stable** | For dropouts, check host CPU load and try increasing the interface buffer one step. |
| **High load** | The mean is at least 30 ms, P95 reaches 40 ms, or input is queuing. Reduce competing GPU work and watch Gaps and Late. |
| **Overloaded** | The mean reaches 40 ms or the queue is large or growing. If this persists, try Q8 instead of F16 and reduce other GPU work. A larger host buffer cannot compensate for sustained generation times above 40 ms. |

**Live** stays green during playback. The load indicator reflects current processing conditions. Nonzero **Gaps**, **Late** and **Clips** counts appear in amber in the session diagnostics. Click **Diagnostics** or the load reading in the lower right to view details in the footer. **Copy report** includes the app version, host executable and version, buffer size, GPU, VRAM, driver, model type inferred from its filename, timing adjustments and the count of steps over 40 ms. Unavailable fields show unavailable or unknown. Review error messages for private information before sharing.

## Troubleshooting

| Symptom | What to check first |
|---|---|
| AI Jam is missing from the list | Check that the host is 64-bit, the complete `AI Jam.vst3` folder is in its scan path, and the rescan has finished. Look under audio effects. |
| The model is missing | Select a fully downloaded `.gguf` with **Browse…**. Reselect it if an existing host project saved an outdated path. |
| Waiting or silent | Check that the track carries audio, then check input monitoring, effect bypass, **AI accompaniment**, and output routing. Offline rendering does not generate accompaniment. If **Paused** appears, resume the host’s audio processing and click **Start** again. |
| CUDA error or audio dropouts | Check the driver, GPU and load indicator above. If the problem persists, include **Copy report** and steps to reproduce it in your report. |

## What has been tested

**v0.2.5** passed automated core tests on Windows and Linux. On Linux, we used simulated inference to verify muting and settings recall in both VST3 and Standalone. We also tested host automation with the VST3 editor closed.

Version 0.2.0 was tested on Windows 11 x64 with an RTX 5070 and Q8 in a dedicated VST3 host at 44.1 and 48 kHz, with 256-sample buffers. We verified live changes to parts, knobs, and faders, recovery after silence, and continued playback while closing and reopening the editor.

End-to-end testing in SONAR and Gig Performer / SYNCROOM and hardware testing on other GPU series are pending.

## Licensing

The repository also contains source code for an experimental standalone version. Only the VST3 binary is officially distributed. Building or distributing the standalone version requires compliance with the applicable AI Jam, JUCE, Steinberg ASIO and NVIDIA CUDA licence terms.

The AI Jam Windows VST3 binary is free to use. This distribution uses JUCE 8.0.12 under the JUCE 8 Starter terms. The bundled CUDA runtime is subject to NVIDIA's terms. The licence for AI Jam-owned code, third-party credits and runtime conditions are in their respective documents. [LICENSE](LICENSE) · [NOTICE](NOTICE.md) · [Distribution terms](DISTRIBUTION-TERMS.md)
