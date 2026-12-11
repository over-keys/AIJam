# AI Jam 0.4.4 Preview — Windows standalone / VST3

> 旧版の開発記録です。現行版の導入は [README](../README.md)、ライセンスと配布条件は [NOTICE](../NOTICE.md) を参照してください。

Magenta RealTime 3 GGUF を使い、楽器の音を入力してリアルタイムに AI 伴奏を生成するアプリです。RTX 5070、MOTU ASIO で動作確認済みの v0.2.1 を基にしています。Standalone と VST3 の v0.4.4 のソースを収録しています（EXE、VST3バイナリ、モデル、依存ライブラリは同梱しません）。最新の Windows ビルド、UI の実表示、CUDA/ASIO および Gig Performer / SYNCROOM 実機テストは未実施です。

## 更新（既存のビルド済みプロジェクトから）

1. AI Jam を終了し、現在のソースをバックアップしてください。
2. ZIP 内の `AIJam-Standalone` の内容を既存プロジェクトフォルダに上書きしてください。`deps`、`build-engine`、`build-app` は削除・移動しないでください。独自変更がある場合は差分を確認してください。
3. PowerShell で以下を実行します。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build-app.ps1
```

既存の JUCE と CUDA エンジンを再利用してアプリのみ再ビルドします。`build-app\AIJam_artefacts\Release\AI Jam.exe` を起動してください。元のビルドフォルダのパスを維持してください。

## v0.4.4：スタイルと生成パラメーター（両版共通）

- Style から標準16スタイル（Jazz 5種、洋楽のPop/Rock/Funk/Soul/Blues、J-Pop 4種）を選択できます。スタイルの英文プロンプトは自由に編集できます。
- ユーザースタイルの追加：Style prompt を編集し、Style name に名前を入力して Save。ユーザースタイルはプルダウンの先頭（新規追加順では最新が先）に表示されます。同名の置換と削除は確認付きです。標準スタイルは変更・削除できません。
- ユーザースタイルは Standalone / VST3 共通のユーザーアプリケーションデータ `AI Jam/styles.xml` に保存し、選択肢を開くたびに読み直します。スタイルは名前とプロンプトのみを保存し、AI Parts や生成設定は変更しません。v0.4.3以前の `STYLE_PRESETS` の移行は行いません。
- Advanced を押すと5つの生成設定を調整できます。公式既定値はスライダーの正確な中央に対応し、Reset で一括復元、ダブルクリックで個別復元できます。通常の操作画面にはスライダーを表示しません。

| 設定 | 左端 | 中央（公式既定値） | 右端 | 刻み |
|---|---:|---:|---:|---:|
| Style guidance | 0 | 1.4 | 4.0 | 0.2 |
| Audio guidance | 0 | 0.6 | 2.0 | 0.1 |
| Role guidance | 0 | 3.6 | 4.0 | 0.2 |
| Temperature | 0.5 | 1.0 | 1.5 | 0.1 |
| Top-K | 5 | 30 | 100 | 1 |

左右の範囲は非対称でも既定値が中央になるよう区分線形で変換します。公式の許容範囲のうち、通常の生演奏向けに範囲を限定しています（最適な範囲の実測評価は未実施）。停止中のみ編集でき、Start 時に全5項目を audio.cpp に渡し、長い無音後のストリーム再開始にも同じ設定を使用します。Standaloneの設定ファイルとVST3のギグ状態にそれぞれ保存されます。旧設定で項目がなければ既定値を使用します。

## v0.4.3：入力に応じた自動待機（両版共通）

- Start session でモデルを準備し、Waiting for input で待機します。初回の内部ウォームアップを除き、待機中にAI伴奏を生成・再生しません。入力の40 msブロックのステレオRMSが −60 dBFS 以上になると、検出したブロックから推論を開始します。モデルの再ロードは不要です。
- 演奏中は通常の休符・ブレイクを維持するため、閾値未満が4秒続くまでは推論を継続します。その後200 msでAI出力をフェードアウトし、ストリームとSRC履歴をリセットして次の入力に備えます。予定済みの出力は元の時刻に再生するため、実際の無音到達時刻は再生先行時間の分だけ後になります。フェード中に入力が戻ればリセット前なら200 ms以内に元の音量に戻ります。人間のモニター音と録音入力はゲートしません。
- 閾値と保持時間は固定の初期仕様です。楽器の入力ゲインやノイズフロア、演奏の休符の長さにより、実機での調整が必要な可能性があります。長いブレイクではモデルの音楽的文脈が失われます。自動待機は小節頭の同期や指定楽器のみの生成を保証するものではありません。
- `target_role=bass+drums` 等のロール指定は生成条件であり、出力の楽器を厳密に分離・制限するものではありません。スタイルやガイダンスの既定値は変更していません。240 msの再生基準、ASIO遅延補正、SRCアルゴリズム、CUDAエンジンは変更していません。

## Standalone：演奏の録音

- Start session で演奏を開始し、画面右上の **Record mix** を押すと録音が始まります。録音中は経過時間が表示されます。**Stop recording** で録音だけ終了し、AI伴奏は継続します。Stop session・正常なアプリ終了・音声デバイス停止・推論エラーでも録音を終了し、可能な限りファイルを確定します。
- ステレオの32-bit float WAVを、現在のデバイスと同じ44.1/48 kHzで保存します。保存先はWindowsのユーザーミュージックフォルダ内の `AI Jam`（通常 `Music\AI Jam`）です。日時付きの新規ファイルを作成し、既存の録音は上書きしません。保存後は **Show file** でエクスプローラーに表示できます。
- 録音内容は生の入力（ユニティゲイン、モノ入力は左右に複製）と、再生時刻・AI level適用済みのAI伴奏の和です。Input monitorが0でも人間の演奏は録音されます。これはモニター出力そのものの録音とは異なります。録音用の追加遅延や正規化、リミッターはありません。0 dBFSを超えたサンプルもfloatとして保存しますが、再生・整数PCM変換の際は必要に応じて音量を下げてください。
- 固定容量キュー（約0.5 MiB）から専用スレッドが逐次ディスクに書き込みます。音声コールバックにファイルI/O、ロック、動的メモリ確保を追加しません。ディスクが追いつかない場合は音声処理を止めず録音のみ終了し、保存できた部分と警告を残します。I/Oエラー時はファイルが不完全な場合があります。
- WAV（RIFF）の4 GiB制限に達する前に自動終了します。最大時間は48 kHzで約3時間6分、44.1 kHzで約3時間22分です（1時間あたり約1.38 GB / 1.27 GB）。録音中に強制終了・停電が起きるとWAVヘッダーを確定できない場合があります。正常なStopでは端数サンプルまで保存します。
- 録音はStandaloneのみ。Standaloneは `build-app.ps1` で、VST3は `build-vst3.ps1` で更新できます。audio.cpp、CUDA、SRC、240 ms基準の再生スケジューリングは変更していません。録音データの長さに比例する追加RAM消費はありませんが、従来のaudio.cpp側の生成波形保持は残っています。

## VST3のビルドとGig Performerでの使用

既存のビルド成功環境に本ZIPを上書きした後、PowerShellで以下を実行します。audio.cpp/CUDAの再ビルドは不要です。新規環境では先に下記の `build.ps1` を実行してください。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build-vst3.ps1
```

生成される `build-app\AIJamPlugin_artefacts\Release\VST3\AI Jam.vst3` **フォルダ全体**をVST3のスキャン対象ディレクトリ（例 `C:\Program Files\Common Files\VST3`、管理者権限が必要な場合あり）にコピーし、Gig Performerで再スキャンしてください。内部のDLLだけを移動しないでください。v0.4.0とは同じプラグインIDを維持します。

- Gig PerformerのGlobal RackspaceにAI Jamを1インスタンス配置します（リアルタイム専用オーディオエフェクト。MIDIインストゥルメントではありません）。ホストは44.1または48 kHz、普段のバッファー設定で始め、音切れや遅着があれば増やします。
- GGUF、Style prompt、AI parts（Bass、Drums、Otherの独立したチェックボックス）を指定し、Start sessionを押します。全てオフは `masked` です。Waiting for input 表示になったら演奏してください。入力を検出すると Live / CUDA に変わります。AI levelは伴奏音量、Dry levelは元音の音量です。**既定値はDry level=0（AI伴奏のみ）**。v0.4.0で既に保存したギグのDry levelは保存値を復元するため、連携前に0に設定してください。
- Stop sessionで推論を停止し、モデルをGPUメモリに保持します。Unload modelは停止中に利用できます。演奏中のスタイル・パート変更は不要という方針を維持します。プラグインエディターを閉じても処理は継続します。
- ホストの再生・停止や再生位置に依存しません。ホストの実際のreset/release/prepare、バイパスコールバック、非リアルタイム処理では推論を停止し、明示的なStartが必要です。同一の実行中に音声コールバックが通常のブロック時間より500ms以上長く中断された場合も、再開時に古い伴奏を出力せず停止します。音楽的な無音は下記の入力待機機能で処理し、ホスト中断とは区別します。
- Wet Only（Dry level=0）では起動直後・ロード中・停止後・エラー時に人間の入力を混ぜません。通常のStop時には短いウェットフェードがあります。ホストからバイパス処理を委譲された場合は乾いた音も0です。**ホストがプラグインを完全に迂回する場合はプラグイン側で制御できません。SYNCROOM用途ではGig Performerのバイパスを使わず、AI JamのStopまたは後段のミュートを使ってください。**
- プラグイン設定はGig Performerのギグに保存されます。スキャン・ギグ読み込みでは推論を開始しません。音量パラメーターはホストから操作できます。ユーザースタイルはStandalone版と共有します。
- VST3版はホストのサンプル時刻に対し `240ms − SRC群遅延 + Timing trim` で伴奏を再生します。ASIO遅延はホストの共通入出力経路にあるため、Standalone版と異なりここで差し引きません。先読みをPDC遅延として申告しません（PDC=0）。入力待機と再開、無音後のフェードアウトのため、リアルタイム時にVST3の無限テールを引き続き申告します。ホストが実際に処理を継続するかは実機確認が必要です。
- `audiocpp.dll` とビルド時に検出された関連DLLはバンドルの `Contents\x86_64-win` にコピーされます。CUDA/cuBLAS/cuDNN等の外部ランタイムが別の場所にある場合、必要な再配布可能DLLを同じディレクトリに配置してください。実際に必要なDLLは使用中のaudio.cppビルドの依存関係（Visual Studioの `dumpbin /dependents` など）で確認してください。モデルは別途取得します。スキャン時にはCUDAライブラリをロードしません。
- オフライン生成は対象外です。録音する場合はホストのリアルタイム録音経路を使います。複数インスタンスの同時CUDA実行は未検証です。

### SYNCROOMとの接続

ユーザー環境でSYNCROOMのマルチアウトがGig Performerで利用できることは確認済みです。AI Jamとの統合動作は未確認です。AI JamにSYNCROOM専用APIを追加せず、ホストのルーティングで接続します。

| 経路 | 混ぜる音声 |
| --- | --- |
| AI Jamへの入力 | 自分の演奏 + 他の参加者の受信音声（必要なチャンネルのみ） |
| AI Jamからの出力 | AI伴奏のみ（Dry level=0） |
| SYNCROOM送信 | 自分の演奏 + AI伴奏 |
| ヘッドホン | 自分の演奏 + 他の参加者の受信音声 + AI伴奏 |

AI自身の出力をAI Jam入力に戻さないでください。SYNCROOM受信音を送信側に戻さないでください。人間の音声経路はAI Jamとは並列に確保します。最初はSYNCROOM未接続でWet Onlyを確認し、その後、送信先で受信音の再送がないことを確認してからマルチアウト音声をAI入力に追加してください。Timing trimはまず0に設定します。ネットワーク遅延・各参加者の聴取時刻の差があるため、ローカルでの同期精度を遠隔地にそのまま適用できるとは限りません。

参考：[Gig Performer Global Rackspace](https://www.gigperformer.com/docs_5_0/UserManualOnline/global-rackspace.html)、[SYNCROOM PCマニュアル](https://syncroom.yamaha.com/v2/play/manual/index_pc.html)。

初回の実機確認は、VST3スキャン、44.1/48 kHz、Start/Stop/Start、エディターの開閉、Global Rackspaceに置いた状態でのRackspace切り替え、ギグ保存・復元、Wet Onlyの無音確認、音楽的な拍同期です。その後SYNCROOM経由で受信音が再送されないこと、参加者側の同期、長時間のGaps/LateとRAMを確認します。

## 使い方

### Audio & model（初期設定）

- Browse で MRT3 の Q8_0 または F16 の GGUF ファイルを選択します。
- MOTU ASIO などのデバイス、44.1 kHz または 48 kHz、mono/stereo 入力と stereo 出力を設定します。デバイス一覧はスクロールできます。普段のバッファー設定で始め、音切れや遅着があれば増やします。
- Timing trim は原則 0 ms のまま使用してください。+ は伴奏を遅く、− は早くします。240 ms 基準の同期処理は v0.2.1 から変更していません。

### Performance（演奏）

- Style prompt と AI parts（Bass / Drums / Other、複数選択可）を指定し、Start session を押します。初回はモデル読み込みとウォームアップが行われ、Waiting for input 表示になったら演奏できます。モデル読み込み中は Cancel できます。ただし実行中の CUDA/ライブラリ呼び出しを強制中断するものではありません。
- AI level で伴奏の音量、Input monitor で自分の入力音のモニター音量を調整します。MOTU のダイレクトモニターを使う場合、Input monitor は既定値の 0 のままにしてください。二重モニターやフィードバックを避け、最初はヘッドホンで小音量から試してください。
- Stop session でストリームを終了します。同じモデルなら CUDA モデルとセッションを保持し、次の Start で再利用します。演奏中に音量以外の条件を変更する必要はないという方針に従い、スタイル、ロール、モデル、デバイス、タイミングは停止中のみ変更できます。
- Styleから標準またはユーザーのスタイルを選択し、必要に応じてプロンプトを編集します。保存されるのは名前とプロンプトのみです。詳しくはv0.4.4の説明を参照してください。
- モデル、プロンプト、ロール、生成パラメーター、音量、タイミング、オーディオデバイス設定はユーザーのアプリケーションデータフォルダの `AI Jam/settings.xml` に保存します。停止中の変更を自動保存し、終了時も未保存分を保存します。設定の読み込み失敗時は既定値を使用します。ファイル保存失敗時は警告表示し、停止中に再試行します。モデルの自動起動はしません。
- Stop 後もモデルはメモリに残ります。他のアプリで GPU メモリが必要な場合は、停止中にフッターの Unload model を押してください。モデルとセッションの解放は推論スレッドで行います。解放中は Start と設定変更が無効になり、次回の Start でモデルを再ロードします。別モデルを選んで Start した場合も旧モデルを解放します。CUDA ドライバのコンテキスト等まで完全に解放する必要がある場合はアプリを終了してください。

### Diagnostics（診断）

- Compute/Avg/P95/Peak は 40 ms 分の入力に要する処理時間（SRC・出力コピーを含む）。Avg/P95 は直近最大128ブロックの移動統計。40 ms超過が続くとリアルタイム性を維持できません。
- Gaps は再生予定時刻に伴奏がない連続区間の回数（開始時・再開時の priming、先読み待ち、意図的な無音待機は除外）。Late は期限を過ぎた音声サンプルの累積時間。Gaps と重複するため足しません。デバイス自体のドロップアウトは対象外です。
- Queue は推論待ちの40 msブロック数と最大値。In/AI はピークレベル、Clipped はミックスが±1を超えたチャンネルサンプル数です。
- Model loads は起動後のモデルロード回数。同じモデルで Stop / Start を繰り返しても増えないことを確認してください。Copy diagnostics で直近のセッションに関する情報をコピーできます。
- Scheduled lead は、240 ms のコンテンツ先行時間からドライバ申告の入出力遅延とSRCの群遅延を差し引き、Timing trimを加えた値です。音楽的な拍のずれそのものではありません。

## 新規ビルド

Windows 11 x64、NVIDIA ドライバ、CUDA Toolkit 12.9以降（Visual Studio互換版）、Visual Studio 2022 Desktop development with C++、CMake、Git が必要です。ASCII の短いパス（例 `C:\AIJam`）に展開推奨。モデルは [GGUF 配布元](https://huggingface.co/audio-cpp/Magenta-RealTime-3-GGUF/tree/main) から別途取得してください。まず `magenta-rt3-base-q8_0.gguf` を推奨します。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
```

cuDNN を設定済みであれば `-CuDNN` を指定できます。既存のビルド成功環境では更新用スクリプトを推奨します。audio.cpp の固定リビジョン `df0646611218c71a6684fceaf0e8408b7d46deb4`、JUCE 8.0.12、CUDA sm_120 は従来通りです。新規ビルドにはネット接続が必要です。CUDA/cuDNN の外部ランタイム DLL は公式手順で追加してください。

## 検証

Linux 上で次の8種の単体テストを GCC（警告をエラー扱い）で実行し、合格しました。generation_settings_test、engine_lifecycle_test、input_gate_test、plugin_runtime_test は Clang AddressSanitizer / UndefinedBehaviorSanitizer でも合格しました。

```sh
for t in realtime_test resampler_test engine_lifecycle_test roles_test plugin_runtime_test mix_recording_test input_gate_test generation_settings_test; do
  g++ -std=c++17 -O2 -Wall -Wextra -Werror -pthread -Itests/mock tests/$t.cpp -o /tmp/$t
  /tmp/$t
done
```

- 生成パラメーターの既定値・中央位置・全ステップ・範囲外の補正・文字列変換・標準スタイル名の一意性、および模擬C ABIでの初回と無音後再開始の生成オプションの保持
- キュー・リアルタイム音声制御・Gaps/Late・ゲインランプ・SRCの既存テスト
- 模擬 audio.cpp C ABI による同一モデルの再利用、条件変更、モデル切り替え、キャンセル、エラー後の復旧、終了処理
- 模擬ストリーミングの繰り返し開始・停止、48 → 44.1 → 48 kHz、priming後の予定時刻再生、旧セッションのデータ混入なし
- 模擬APIで停止中のモデル解放、解放完了までのStart拒否、演奏中の解放拒否、解放後の再ロードと再利用
- VST3ホストアダプターのWet Only（初期・停止・バイパス・非対応レートでの無音）、可変ブロック長、mono/stereo、Dry混合、コールバック中断時の停止と再開始

v0.4.2 の録音テストでは、両サンプルレートで模擬エンジンの予定時刻の伴奏と録音PCMが一致し、WAVヘッダー、フルスケール超の保存、可変長コールバック、端数ブロック、停止と再録音、正常終了時の確定、既存ファイル保護を確認しました。ディスク満杯・書き込み中断の実機試験は未実施です。

v0.4.4 の Windows 統合テストと UI 操作確認は未実施です。最初の確認では、設定画面で MOTU ASIO のチャンネル選択・スクロール・44.1/48kHz を確認し、Start/Stop/Start で Model loads が増えないこと、Unload model 後に再ロードされること、80秒以上の演奏で Gaps/Late/Clipping が増えないこと、プリセットとデバイスの設定がアプリ再起動後に復元することを確認してください。AdvancedのUI（中央位置・値の表示・Reset）、ユーザースタイルの保存・削除・先頭表示・両版での共有、VST3のギグ保存・復元もWindows上では未確認です。低解像度・拡大表示や異常終了時の設定保存も Windows 上では未確認です。

## v0.3.1 最終レビューでの軽量化

- 非表示画面の診断文字列生成と不要な色設定・停止中のメーター再描画を省略し、停止中のUIタイマーを10 Hzから5 Hzに変更。演奏中とロード・解放中は従来の10 Hz。保存のデバウンスと失敗時再試行は実時間で管理します。
- 設定の二重XMLシリアライズと変更がない場合のStart時の書き込みを削減。保存失敗時は約5秒間隔で再試行します。
- 停止中にモデルを任意解放できます。通常のStart/Stopではキャッシュを再利用する従来仕様を維持します。
- リアルタイム音声コールバック、推論ループ、DSPヘッダー、240 msのスケジュール式はv0.3から変更していません。WindowsでのCPU・VRAM使用量の改善幅は未測定です。

## 制約

- 44.1/48 kHzのみ。モデル内部は48 kHzステレオ。音声コールバックに GPU処理・動的メモリ確保・mutexを追加していません。
- audio.cpp の公開 API ではライブ中のプロンプト/ロール変更は行いません。新しいストリームで設定を変更します。
- AI Jam用のaudio.cppは、ライブ生成波形の全履歴をRAMに保持しません。音声イベントは逐次処理され、演奏の文脈は継続します。
- VST3はリアルタイム演奏用のオーディオエフェクトです。非リアルタイム処理ではAIを停止し、Dry levelに従って出力します。ホスト内の選択中のプロンプト・モデル・生成設定はプラグイン状態として保存されます。ユーザースタイルのライブラリはStandaloneと共通です。

設計根拠・ユーザー環境での v0.2.1 測定結果は `DEVELOPMENT.md` を参照してください。

## 参照・ライセンス

- [audio.cpp](https://github.com/0xShug0/audio.cpp) / [MRT3 streaming contract（固定版）](https://github.com/0xShug0/audio.cpp/blob/df0646611218c71a6684fceaf0e8408b7d46deb4/docs/models/magenta_realtime_3.md)
- [Google Magenta RealTime 3](https://magenta.withgoogle.com/mrt3) / [HelloA2A timing reference](https://github.com/magenta/magenta-realtime/blob/main/examples/hello_a2a/HelloA2aProcessor.h)
- [GGUF](https://huggingface.co/audio-cpp/Magenta-RealTime-3-GGUF): weights CC BY 4.0、Google Magenta authors. 上流コード Apache 2.0。
- [JUCE 8.0.12](https://github.com/juce-framework/JUCE/blob/8.0.12/LICENSE.md): AGPLv3 または商用ライセンス。利用・配布形態に応じたライセンスを遵守し、ASIOやその他の依存ライブラリの条件も確認してください。
