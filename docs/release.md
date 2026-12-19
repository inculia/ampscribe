# AmpScribe の Windows 版を配布する

この手順は、リポジトリの公開後に GitHub Releases に Windows x64 版を添付するための準備です。`package.sh` 自体はタグやリリースを作らず、アップロードも行いません。

## ブラウザから下書きを作る

[release ワークフロー](../.github/workflows/release.yml)は、GitHub の画面から手動で実行できます。タグを push する環境がなくても、ブラウザだけで下書きまで作れます。

1. `src/Plugin.cpp` の版、変更履歴と `docs/release-notes/v<版>.md` を `main` に入れます。
2. **Actions** → **release** → **Run workflow** を開き、ブランチに `main` を選んで、タグに `v1.0.1` のような版を入力して実行します。
3. 下書きの ZIP と SHA-256 を確認し、問題がなければ **Publish release** を押します。公開した時点で、ビルドした `main` のコミットに GitHub がタグを付けます。

手動実行は次の場合に止まります。

- `main` 以外から実行した場合
- タグが既にある場合
- タグが本体の版と一致しない場合

公開時のタグ作成でワークフローが再び動いても、リリースが既にあればビルドを省きます。下書きを作り直すときは、既存の下書きを削除してから実行します。

## タグを受け取るビルド

GitHub が提供する `ubuntu-24.04` の x64 ランナーを使い、対象のタグをチェックアウトします。シェルの環境変数 `RELEASE_TAG` に `github.ref_name` の値を渡して、リポジトリ直下で `sh ./package.sh` を実行します。タグを直接シェルのコードに埋め込まないでください。手元で同じタグを指定する例です。

```sh
RELEASE_TAG=v1.0.1 sh ./package.sh
python3 tools/package.py --check
(cd dist/release && sha256sum -c AmpScribe-1.0.1-Win64.zip.sha256)
```

アップロード対象は次の2点だけです。毎回クリーンなチェックアウトを使います。

| 成果物 | 内容 |
| --- | --- |
| `dist/release/AmpScribe-1.0.1-Win64.zip` | VST3 フォルダー、使い方、変更履歴、日本語 HTML・PDF、LICENSE、第三者の表示 |
| `dist/release/AmpScribe-1.0.1-Win64.zip.sha256` | ZIP 全体の SHA-256 とファイル名 |

- [配布用の係数](../src/Network.h)は Git に含まれます。学習、録音の取得、個人のファイル、専用のシークレットはビルドに不要です。研究用に再生成した `src/build/Network.h` は参照しません。
- タグを指定した GitHub ホストの Linux x64 環境に限り、`package.sh` が不足する Pandoc と日本語フォントを apt で準備し、[固定したパッケージ](../tools/release-linux.txt)をハッシュで照合して `build/release-tools` に入れます。Python 3.12 と pip、g++、GNU Make を想定しています。ブラウザーはランナー上の Chrome または Chromium を使い、見つからない場合は Playwright から Chromium を取得します。
- [ビルド用ライブラリ](../src/prepare.py)の取得にも通信します。取得した DPF、Pugl、PlutoVG の ZIP は SHA-256 で照合します。音作りと演奏はオフラインで動作します。
- `RELEASE_TAG` を指定すると、[製品の版](../src/Plugin.cpp)と一致しないタグをビルド前に拒否します。係数は [検証済みの SHA-256](../tools/package.py) が一致しない場合も停止します。モデルの変更手順は [ビルド手順](../src/BUILD.md) にあります。
- `sh ./test.sh` は推定器を含む C++ 試験と ZIP 作成ツールの試験を実行します。続いてガイドとコードを照合し、VST3 と説明書を作成します。ZIP の内容は明示したファイルだけに絞り、重複、内容、チェックサムを照合します。

## 手元での準備

Linux x86_64 で Python 3.12、pip、g++、GNU Make、Pandoc、Noto Sans CJK JP と Chromium の実行環境を用意します。ローカルやセルフホスト環境では `package.sh` がシステムのパッケージを変更することはありません。次はリポジトリ直下での準備例です。

```sh
python3 -m venv build/venv
. build/venv/bin/activate
python3 -m pip install --only-binary=:all: --require-hashes -r tools/release-linux.txt
export ZIG="$(python3 -c 'import pathlib, ziglang; print(pathlib.Path(ziglang.__file__).with_name("zig"))')"
python3 -m playwright install --only-shell chromium
```

Chromium が既にあれば最後のインストールを省けます。`CHROMIUM` で実行ファイルを指定できます。冒頭の手順で配布物を作成します。タグを作らず手元で試す場合は `sh ./package.sh` だけでも実行できます。

## 配布前に確認すること

1. 公開先が `inculia/ampscribe` で、配布するコードがレビュー後の `main` にあることを確認します。公開リポジトリでは下書きの公開前も、push したタグやワークフローのログが見える場合があります。タグは公開できる状態になってから付けてください。
2. ZIP を新しいフォルダーに展開します。`AmpScribe.vst3/Contents/x86_64-win/AmpScribe.vst3` があることを確認し、Windows の実機でスキャン、演奏、音源読込、プロジェクトの保存と再読込を試します。確認した DAW と版を記録します。
3. 下書き作成時はビルド用の読み取り権限と公開用の書き込み権限を分けます。上記の ZIP と SHA-256 の2点だけを添付し、`dist/` 全体やキャッシュをアップロードしないでください。11種類の標準音色はモジュール内にあり、追加の `.ttai` は不要です。デモ音声も含みません。
4. リリースノートには対象 OS、VST3 フォルダーの設置方法、署名の有無、ライセンス、未確認の環境を記載します。GitHub の自動生成する Source code にはビルド済み VST3 が含まれないことも明記します。
5. 下書きの添付を取得し、ハッシュと展開結果を確認してから手動で公開します。公開後に修正が必要な場合は変更履歴と版を進め、別のタグを使います。

## ダウンロードした ZIP の確認

Windows PowerShell でダウンロード内容を確認する場合は、次の表示値を添付の `.sha256` と照合します。

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath .\AmpScribe-1.0.1-Win64.zip
```

ハッシュは実際に配布する ZIP に対して計算してください。Windows モジュールと対応する Chromium の PDF の日時には、版の基準日または `SOURCE_DATE_EPOCH` を使います。係数を固定してもブラウザー、フォントやコンパイラーの違いで ZIP の値が異なる場合があります。SHA-256 はファイルの完全性を確認するための値です。発行元を保証する電子署名とは役割が異なります。署名する場合は、署名後のモジュールを使って ZIP とチェックサムを作り直してください。
