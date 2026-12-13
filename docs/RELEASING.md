# Windows VST3 release checklist

This procedure produces the Windows VST3 ZIP and `SHA256SUMS.txt`. Keep build records locally. Review the [source publication scope](SOURCE-AND-LICENSES.md) when preparing changes for the public repository. GitHub Releases makes source archives available from the release tag.

## Actions / 配布手順

1. 作業ブランチにpushし、**Portable core tests** のWindowsとLinuxの成功を確認します。
2. **Actions → Build Windows VST3 → Run workflow** で作業ブランチを選びます。配布条件を確認し、CUDAの条件に同意できる場合にチェックして実行します。初回は旧名 **Windows CUDA compile check** で表示されることがあります。
3. 実行結果の **Artifacts** から `Windows-VST3-実行ID-試行番号` をダウンロードし、外側のアーカイブを展開します。保存期間は14日です。公開リポジトリの成果物は読み取り権限を持つログインユーザーがダウンロードできます。Standaloneはビルド確認のみです。
4. **内側のZIP** をそのまま保管し、下のコマンドでSHA-256を確認します。実行サマリーと照合してから、展開したVST3をWindowsの実機でテストします。下記チェックリストも確認します。
5. 合格したコミットを **Create a merge commit** またはfast-forwardでmainに統合します。SquashやRebaseでコミットを作り直した場合や、別の変更が混ざった場合は、mainで再ビルドしてそのZIPを再テストします。
6. **Actions → Publish tested Windows VST3 → Run workflow** でmainを選び、ビルドの実行IDと、実機確認した内側のZIPのSHA-256を入力します。**実行すると公開されます。** タグはビルド元コミットに付きます。再ビルド、ZIPの再圧縮、既存タグの上書きは行いません。ビルドを再実行した場合は最新の試行のZIPが対象です。

```powershell
Get-FileHash .\AIJam-*-Windows-VST3.zip -Algorithm SHA256
```

## Release checklist

1. Confirm that the maintainer controls the rights in the AI Jam-owned code and has the applicable JUCE 8 Starter seat. Record eligibility under §§1.2.1 and 1.6–1.7, including the last 12 months of JUCE-related funding and revenue. Recheck after any change. Use an appropriate higher tier or stop development and distribution if required by §1.14.
2. Use the Visual Studio 2022 x64 developer environment. Check the publisher's applicable Visual Studio terms and the [Visual Studio 2022 REDIST list](https://learn.microsoft.com/en-us/visualstudio/releases/2022/redistribution#visual-c-runtime-files). Take the unmodified CRT and OpenMP files from that installation's x64 REDIST directory.
3. Follow the [VST3 build and packaging recipe](BUILD-CANDIDATE.md). Review the CUDA DLL inventory against Attachment A, confirm each file comes from the matching NVIDIA toolkit, and keep CUDA's full EULA in the ZIP. Present or link the bilingual distribution terms on the download page before the download. Receive and investigate reports of NVIDIA SDK misuse, notify NVIDIA in writing of known or suspected noncompliance as required by §1.1.2(6), and enforce the downstream terms. Protect users' privacy, security and legal rights. [CUDA EULA](https://docs.nvidia.com/cuda/archive/12.9.1/eula/index.html)
4. Test the extracted ZIP with a 64-bit VST3 host on a clean Windows PC with the NVIDIA driver. Run model load, playback, Start/Stop and silence/restart, and confirm the runtime DLLs were loaded from the package. Keep the test scope and tested GPU explicit.
5. Review the proposed source changes, Actions logs and artifacts, and staged release assets for unintended content. Tag the exact source commit used for the binary. Keep prior tags and releases intact.
6. After approval for the release, attach the VST3 ZIP and its checksum to GitHub Releases. Put the distribution terms before the download links and disclose that the ZIP is unsigned. Include VST3 as the only binary asset.
