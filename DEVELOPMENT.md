# AI Jam — design record

## 確定仕様（v0.2.1）

ユーザー環境での検証結果（2026-12-10、同一ギター音源、MOTU ASIO 256 samples、各82秒）。以下はユーザーからの実測報告であり、本開発環境での再測定値ではない。

| 項目 | 44.1 kHz | 48 kHz |
|---|---:|---:|
| デジタルループバック実測 | 14.58 ms | 13.42 ms |
| ASIO申告I/O合計 | 14.67 ms | 13.48 ms |
| 補正込み同期時刻の推定 | 240.01 ms | 240.00 ms |
| ギターと伴奏の拍のずれ（概算） | 約8 ms遅れ | 約14 ms遅れ |
| Gaps/Late/Clipping | 0 | 0 |

先行する48 kHz 40秒試験で推論平均15.9 ms、P95 16.9 ms、最大19.6 ms。44.1 kHz のSRC群遅延実測1.392 ms、補正の丸め誤差約0.009 ms。拍のずれは250 ms周期の発音特徴に基づく概算で、区間によって先行・遅れが変動した。一律の追加補正の根拠はない。アナログ端子の実測、テンポの揺れる実演での聴感評価は未実施。

**240 ms を短縮すること自体を目標にしない。** HelloA2A の学習上の先読み320 msから encoder/decoder lookahead 各40 msを差し引くと、最新入力フレーム先頭から240 ms、収集完了後から200 ms。現行アプリは入力フレームの開始時刻に `hz*240/1000 - driverIO - conversionDelay + timingTrim` を加えたサンプル時刻を使用する。audio.cpp の初回 priming は開始時のみに扱い、定常時の補正には加えない。音楽的同期と物理的処理遅延は別の指標である。

## v0.3 の変更範囲

- CUDAモデルとセッションを同一の永続ワーカースレッドで保持。Stopで `audiocpp_stream_reset`、同じモデルのStartで新しいrequestを用いる。モデル変更・例外時にキャッシュを解放。公開APIに条件更新用のAPIはなく、ユーザー指定により演奏中の条件変更は実装しない。
- `Realtime.h` と `Resampler.h` は v0.2.1 とバイト単位で同一。`JamEngine.h` の音声処理ループ・再生時刻の計算も同じ。音声のスケジュールは変えない。
- GUIは Performance / Audio & model / Diagnostics の3画面。演奏条件は停止中のみ編集可能。モデルとデバイス設定を保存し、モデルは自動起動しない。スタイルプリセットはpromptとroleのみ。設定ファイルは一時ファイルからの置換で更新。
- 上流固定リビジョンとJUCEバージョンは変更しない。アプリのみ再ビルド可能。VST3化は別タスク。

## 残る確認

v0.3 WindowsビルドとRTX 5070/MOTUによる実機テスト、モデル保持時のVRAM実測、プリセット/設定保存の実動作、UIレイアウトとDPI拡大時の視認性、長時間演奏。audio.cpp のストリーム中の波形保持に伴うRAM増加は上流由来で、今回修正していない。UIの完成度は実機確認後に判断する。


## v0.3.1 最終レビュー・軽量化

- 非表示ページの文字列生成・描画を抑制し、停止中UIタイマーを5 Hzに変更（演奏中・処理中10 Hzは維持）。停止時のレベル表示をクリアし、診断値は保持する。
- 不要な設定書き込みと重複XMLシリアライズを減らし、保存失敗時は約5秒間隔で再試行する。
- Unload model を追加。停止中のみ実行でき、既存CUDAワーカーがモデルとセッションを解放する。解放中は再開始できない。通常のStart/Stopはキャッシュを維持する。
- 音声コールバック、推論ループ、Realtime.h、Resampler.h、240 ms基準のスケジュール式がv0.3と同一であることを比較確認。audio.cpp、JUCE、CUDAの構成は変更なし。
- GCC警告エラー扱いとClang ASan/UBSanで3テストを実行し合格。模擬APIでは演奏中の解放拒否、解放中の再開始拒否、解放後の再ロードと再利用も確認した。
- Windows GUIビルド、操作性、実機CUDA/ASIO、CPU/VRAM改善幅は未確認。依存ライブラリを取得できないLinux環境であるため、GUIビルドは実施していない。演奏中の生成波形保持（約23 MB/分）は固定audio.cpp側の仕様で、無停止の演奏を維持するため今回変更していない。


## v0.4.0 Preview — Standalone + VST3

- 単体版とVST3版で `JamEngine.h`、`Realtime.h`、`Resampler.h`、`RoleSelector.h`、テーマを共有。単体版の240ms基準とASIO補正式、SRCは維持。DAWのオーディオエフェクトではハードウェア遅延を差し引かず、ホストの入出力タイムラインに合わせる。PDC=0。SONARでの音楽的同期は未実測。
- Bass/Drums/Otherを独立したチェックボックスに変更。全オフはmasked。3ビットの整数を保存し、リクエスト時に上流のロール名に変換。旧プリセット移行はユーザー指定により行わない。旧モデルパス、デバイス等は維持する。旧ロールは既定値に戻る。
- VST3はmono/stereo入力、stereo出力のリアルタイムFX。DAWの音量オートメーションに対応。推論開始は明示的なStartのみ。ストリーム停止時の短いウェットフェード、ホスト停止・シーク・ループ・バイパス・非リアルタイム処理での停止。プラグインのプロジェクト状態保存と遅延DLLロードを実装。オフライン生成なし。
- Windows VST3バイナリは未ビルド。配布物はソースとビルド手順。SONAR実機でのスキャン、UI、リアルタイム生成、同期、保存復元、CUDA依存DLLの配置を確認する必要がある。

## v0.4.1 Preview — Gig Performer / SYNCROOM

- 主対象はGig Performerのリアルタイム演奏（ユーザー環境のSYNCROOM Multi Out動作は確認済み）。AI Jam統合・遠隔地の同期は未実測。専用ネットワーク機能は追加せず、Global Rackspaceで音声を並列にルーティングする設計。
- VST3のDry level既定値と初期ゲインを0に変更し、停止中やバイパス処理でも受信音が意図せず送信経路へ混ざることを防ぐ。ホスト外部バイパスによる迂回は制御不可のため、AI Jam内のStopまたは後段ミュートを用いる。保存済みのDry levelは維持。
- Wet Onlyでは推論エンジンをin-placeで呼び、従来の一時ステレオバッファと追加ミックスを省略。停止後のフェード終了時はバッファをゼロクリアするだけ。Dry mixを選んだ場合の5msスムージングは維持。
- ホストのtransport参照とstop/seek/loop追従停止を廃止。オーディオライフサイクルによる停止は維持。ライブ処理中に実際のコールバックが500ms（前ブロック時間を除く）以上中断した場合、再開時に停止して旧伴奏を破棄する。通常の無音演奏では中断としない。リアルタイム時の無限テール申告はJUCE 8.0.12のVST3ラッパーが `kInfiniteTail` に変換する仕様に基づく。
- 既存のプラグインID、PDC=0、240ms基準、SRC、モデル再利用、Standaloneの機能は維持。Standaloneのソース変更は表示バージョンのみ。上流audio.cppの波形保持を削除するには別途エンジン変更と再検証が必要であり、今回は行わない。推論ストリームの定期リセットも行わない。
- GCCおよびClang ASan/UBSanによるportable tests。Gig PerformerのVST3実機スキャン、ルーティング、Rackspace切り替え、ホストライフサイクル、長時間RAM、CPU削減幅は未確認。

## v0.4.2 — Standalone mix recording

- 演奏中のRecord mix / Stop recordingと経過時間、Show fileを追加。WindowsのMusic/AI Jamに日時付きステレオIEEE float WAVを書き出す。
- モニターのDry gainには依存せず、入力のユニティゲインと予定時刻・Wet gain適用済みAI伴奏を加算する。録音のための新たなタイミング補正は行わない。録音時のみEngineのテンプレートsinkへ分岐し、既存の出力式・タイムライン・統計・SRCを維持。VST3は従来のno-op sinkを使用。
- 約0.5 MiBのSPSCキューでディスクワーカーに引き渡し、停止時は残りのパケットと端数を保存してWAVヘッダーを確定。キューあふれ・RIFFサイズ制限・I/Oエラー時は録音だけを停止する。デバイス停止やセッション終了時も録音を止める。ディスク容量不足・強制終了の実機検証は未実施。
- audio.cpp/CUDA、プラグインの仕様・バージョン・ID、240 ms基準、ASIO補正、SRCは変更しない。Standaloneのバージョンのみ0.4.2。
- GCCの6テストとASan/UBSanで検証。録音の実機動作、WindowsビルドとGUI、録音時のCPU負荷は未確認。

## v0.4.3 — input-aware live accompaniment

- ユーザー提供のv0.4.2録音ではギター入力前の無音区間にAIの大きな自由生成、指定外の楽器らしい音、小節頭のずれが報告された。ロールトークンは従来どおり `bass+drums`。指定外の楽器が混ざる原因をモデル出力から厳密に特定したわけではない。
- 両版共通の40 ms入力ゲートを追加。−60 dBFS RMS、4秒の保持、200 msフェード。無音待機中はライブ推論を実行しない。モデルは保持し、長い無音後はストリームだけリセット・再準備。SRC履歴をリセットし、入力のモデル時刻は各ストリームでゼロから、出力は従来のデバイスサンプル時計と先行時間で指定する。意図的な無音・primingをGapsから除外し、本来再生すべきブロックの欠落は検出する。
- 240 msの同期式、ASIO補正、SRCフィルター、モデル、生成条件、録音ミックスは維持。実際の拍・小節頭、楽器指定遵守、ノイズ環境での閾値適合性、GPU負荷はWindows実機未評価。

## v0.4.4 — shared live style presets and bounded generation controls

- Standalone / VST3 共通の `GenerationSettings.h`、`GenerationPanel.h`、`StylePicker.h`。公式の `guidance_scale=1.4`, `audio_guidance_scale=0.6`, `role_guidance_scale=3.6`, `temperature=1.0`, `top_k=30` を保持し、停止中のみ編集。区分線形スライダーで既定値を中央に置き、整数単位の丸めと範囲制限でABI渡しの値を固定。
- 標準16スタイルとユーザースタイル共通ライブラリ `styles.xml`。ユーザー追加分を先頭に表示、設定は名前とプロンプトのみ。複数プロセスの更新はGUI側でロックし、一時ファイルから保存。旧プリセットは移行しない。
- 新規リクエスト作成時にのみ5項目を設定。自動無音リセットも同一リクエストを使う。リアルタイム音声経路、録音、SRC、240ms同期、input gate、モデル再利用、VST3 ID、Wet Only仕様は維持。
- GCCの警告エラー付き8単体テスト合格（新規 generation_settings_test、mock C ABIでリクエストの設定と自動リセット後の保持も確認）。変更に関連する4テストはAddressSanitizer / UndefinedBehaviorSanitizerでも合格。Windows/JUCE GUIビルド、ユーザースタイルのファイル保存・UIの実動作、GPU上の生成条件の音楽的評価は未実施。

## v0.5.0 — public preview preparation

- Preserve `JamEngine.h`, `Realtime.h`, `Resampler.h`, `InputGate.h`, `PluginRuntime.h` and recording/generation controls. No timing or real-time algorithm changes.
- Shared first-run model discovery, explicit downloader with upstream revision/size/SHA-256 checks, optional multi-architecture private Windows ZIP staging, English/Japanese public documentation and CI definitions. Existing developer build defaults to SM120.
- Windows builds, PowerShell scripts and Hugging Face API response have not been exercised here; license compatibility of the combined CUDA binary has not been cleared. No public repo or binaries published.

## v0.5.1 — volume control precision

- Standalone and VST3 volume controls display two decimal places; VST3 now uses the same 0.01 step as Standalone. Range, defaults, gain smoothing and audio timing are unchanged.

## v0.5.2 — AI level default

- Default AI level is 0.80 in Standalone, VST3 and the shared engine. Existing saved values are retained. No other gain settings or processing changes.
