# ビルドとテスト

## ソースから Windows 版を作る

[AmpScribe のソース](https://github.com/inculia/ampscribe) を取得し、リポジトリ直下で実行します。ビルドと学習には Linux x86_64、Python 3.12、GNU Make、g++、curl を使用しました。演奏するパソコンには Python や C++ の開発環境は不要です。

### 1　基本動作を確かめる

```sh
sh ./test.sh
python3 docs/tools/check.py
```

オーディオと説明書の基本テストは通信しません。学習済み係数がない場合、推定器を必要とするテストは省略され、その旨が表示されます。

### 2　依存関係と係数を用意する

```sh
python3 -m venv build/venv
. build/venv/bin/activate
python3 -m pip install -r src/lab/requirements.txt
python3 -m pip install --target build/toolchain ziglang==0.13.0
sh ./train.sh --fetch
```

この例では最初に外部からパッケージと録音を取得します。録音の利用条件は[出典と利用条件](08-evidence.md)をご覧ください。

### 3　推定器を含めて検証する

```sh
REQUIRE_NETWORK=1 sh ./test.sh
sh ./build.sh
```

`REQUIRE_NETWORK` はニューラルネットの有無を確認するための指定です。最初のビルド時には DPF、Pugl、PlutoVG の決められた版を取得します。完成した **dist/AmpScribe.vst3** フォルダー全体を DAW に設置します。

*詳細　[ビルドとキャッシュの指定方法](../src/BUILD.md) ・ [取得先と検査値](../src/prepare.py)*

## 学習用の録音と評価用の録音

[Guitar-TECHS](https://zenodo.org/records/14963133) の実際のギター演奏を使います。録音の切り出しより先に、収録ファイル単位で用途を分けます。ギターの合成音やノイズを学習用の演奏には使いません。

| 用途 | 直録り | 1.5秒の区間 | 回路と条件を変えた後 |
| --- | ---: | ---: | ---: |
| 学習 | 13本 | 780 | 17,160例 |
| 開発 | 3本 | 144 | 1,584例 |
| 最終評価 | 6本 | 144 | 1,584例 |

学習の13本は P3 の楽曲 01〜09 と、P1 のミュート、ビブラート、和音など4本です。開発には P3 の10と P1 の2本、評価には P3 の11・12 と未学習の奏者 P2 の4本を使います。同じ演奏者の別録音を含むので、区間の数を奏者の数と混同しないでください。

### 学習の流れ

1. [corpus.py](../src/lab/corpus.py) が [録音一覧](../src/lab/recordings.json) と照合し、48 kHz の録音をキャッシュします。学習だけなら開発分を含む16本を取得します。
2. [parts.py](../src/parts.py) が演奏区間を選び、[examples.cpp](../src/examples.cpp) が11種類の回路で処理します。学習では1区間から条件を変えた2組を作ります。
3. [train.py](../src/train.py) が分類器2個と回帰器1個を学習し、基準スペクトルと感度表を求めます。`src/build/Network.h` に書き出し、ビルド時に組み込みます。

### キャッシュを再利用する

取得済みの環境では `sh ./train.sh` で再生成できます。`LABDATA` にキャッシュを、`GUITAR_ARCHIVES` にダウンロード済み ZIP のディレクトリを指定できます。外部のアンプやマイクの音、EGFxSet の録音は学習には使いません。

*計算の仕様　[学習と評価の手順](../src/MODEL.md) ・ [C++ での推定](../src/Inference.h)*

## 変更箇所からテストを選ぶ

| 変更箇所 | 確かめること | テスト |
| --- | --- | --- |
| アンプと信号経路 | 各入力レベル、有限値、左右の動作 | [test.cpp](../src/test.cpp) |
| 推定と保存 | 特徴量、補正、破損した状態の拒否 | [test_trace.cpp](../src/test_trace.cpp) |
| 詳細 EQ | 手動設定、補正モード、状態復元 | [test_advanced.cpp](../src/test_advanced.cpp) |
| 回路の変更 | 11 × 11 の切替、複数のレート | [test_circuits.cpp](../src/test_circuits.cpp) |
| Windows と画面 | バス、パラメーター、クリック位置、再表示 | [Host.cpp](../src/Host.cpp) |
| 測定系 | 分割、音量、ノイズ推定の整合性 | [test_lab.py](../src/lab/test_lab.py) |

最初の4本は `sh ./test.sh` で実行できます。Windows の動作確認と測定系の試験には[追加の準備](../src/BUILD.md)が必要です。

### 学習に使わなかった演奏を評価する

ビルド後に `src` へ移動します。以下は全録音を取得する例です。最終評価の特徴量を別ファイルに生成し、C++ で推定します。

```sh
cd src
python3 lab/corpus.py --fetch
sh ./generate.sh --test
g++ -O3 -std=c++17 evaluate.cpp -o build/evaluate
build/evaluate --test
```

### 実際に出る音も確かめる

[測定手順](../src/lab/README.md)で比較用ソフトを準備して、`src` から `bash lab/reproduce.sh` を実行します。測定結果は `build/measurements` に作られます。上書きを防ぐため、実行ごとに新しい出力先を指定してください。

## 試聴とガイドを再生成する

### 演奏の試聴用 HTML

測定用ライブラリと録音の準備後、`src` で実行します。音声の変換に FFmpeg、操作テストに Python Playwright と Chromium を使います。

```sh
lib=build/measurements/ampscribe.so
python3 lab/listen.py build/listen --lib "$lib"
python3 lab/listen.py build/listen --lib "$lib" --compare
python3 lab/listen.py build/listen --html build/listen.html
python3 lab/test_player.py build/listen.html
```

- **弾き方を選ぶ**　コードワーク、ミュート、アルペジオなど実演10種類に原音と11回路を用意します。比較する音の間で聴感上の音量差を抑えます。
- **演奏補正を比べる**　6例を用意し、同じフレーズでお手本と、読み込んだ直後、演奏に合わせて調整した後を比較します。
- **録音の扱い**　再配布時には [CC BY 4.0 の表示](../licenses/Guitar-TECHS.txt) を残します。音源、HTML、個人のプリセットはソース管理外です。

### このガイド

リポジトリ直下で実行します。図の測定は g++、HTML の作成は Pandoc、PDF の出力は Playwright と Chromium、和文表示には Noto Sans CJK JP を使います。

```sh
python3 docs/tools/figures.py
python3 docs/tools/check.py
python3 docs/tools/build.py --pdf
```

HTML は `build/docs`、PDF はその下の `pdf` に生成します。画像は HTML に埋め込まれます。PDF は A4 縦で、節ごとに改ページします。フォントで行数が変わる場合に備え、フッターとの間隔を出力前に検査します。

*実装　[図の作成](tools/figures.py) ・ [本文の照合](tools/check.py) ・ [印刷](tools/build.py)*
