# Windows クイックスタート

Windows 11 x64、NVIDIA RTX 20／30／40／50シリーズ、対応するドライバーが必要です。CUDA 12.9 Update 1 の検証候補では Windows ドライバー 576.57 以降を使用してください。CUDA と Microsoft の必要なランタイム DLL は同梱済みです。Visual Studio、CMake、Python、CUDA Toolkit のインストールは不要です。GPUアーキテクチャ対応と、実時間動作や必要VRAMの充足は別です。まずQ8を試してください。

1. ZIPをすべて展開します。これは署名なしの非公開検証候補です。
2. [Hugging Faceのモデル一覧](https://huggingface.co/audio-cpp/Magenta-RealTime-3-GGUF/tree/main) を開き、配布元の条件を確認します。初回は **Q8（約3.6 GB）** の `magenta-rt3-base-q8_0.gguf` を選び、ファイルページのダウンロードボタンから保存します。F16（約5.7 GB）を使う場合は `magenta-rt3-base-f16.gguf` を選びます。どちらか一つで始められます。
3. Standaloneは `AI Jam.exe` を起動し、Audio & modelでインターフェースを選びます。44.1 kHzまたは48 kHzで、普段のバッファー設定のまま始めます。音切れや遅着が出る場合は、バッファーを大きくして試します。ASIOの場合はインターフェースのドライバーを使用します。
4. VST3は `AI Jam.vst3` フォルダーごとVST3フォルダー（通常 `C:\Program Files\Common Files\VST3`）に置いて、64ビットDAWで再スキャンし、楽器音声のトラックにエフェクトとして挿入します。
5. **Browse…** でダウンロードが完了した `.gguf` を選びます。Styleを選び、AIレベルを低くしてStart sessionを押し、Waiting for inputの表示後に演奏します。初期設定ではDrumsのみがオンです。

AdvancedのSensitivity（既定値50）で、小さい入力を演奏として検出する感度を調整できます。演奏が終わったらStop sessionを押してください。入力待機中でも会話に反応することがあります。
