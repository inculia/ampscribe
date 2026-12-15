# Windows x64 VST3 のビルド

[演奏者向けの手順](../README.txt) / [学習の仕様](MODEL.md) / [測定と試聴](lab/README.md)

## 1. 最小の確認

Linux x86_64、POSIX sh、Python 3.11 以降、GNU Make、C++17 対応の g++ が前提です。以下はリポジトリ直下から実行します。

```sh
sh ./test.sh
python3 docs/tools/check.py
```

`test.sh` は [配布用の係数](Network.h) を使って、アンプ、スペクトル解析、回路推定、音色の入出力、補正、回路切替をテストします。録音を取得せず、推定器の検証も毎回実行します。

## 2. コンパイラーを用意する

検証した構成は Linux x86_64、Python 3.12、Zig 0.13.0 です。初回はパッケージとビルド依存関係の取得に通信を使います。ビルド環境に対応する Zig がある場合は、このインストールを省略できます。

```sh
python3 -m pip install --target build/toolchain ziglang==0.13.0
```

## 3. VST3 を作る

```sh
sh ./build.sh
```

[prepare.py](prepare.py) が DPF、Pugl、PlutoVG の固定版 ZIP を取得し、SHA-256 と展開先を検証して `src/build/deps` に展開します。VST3 のバス交渉、パラメーター、状態復元、エディターなどに対する調整もこのスクリプトに集約しています。適用箇所を見つけられない場合は停止します。dr_libs とサブセット済みフォントはソースに含まれます。

- 画面は PlutoVG で CPU 描画し、Windows の `StretchDIBits` で表示します。Pugl の Win32 スタブはウィンドウとデバイスコンテキストだけを作るよう調整し、OpenGL 対応のピクセル形式を要求しません。仮想画面でテストするときは、検証ツールの終了コードに加え、エディターの実表示と Pugl の初期化エラーの有無も確かめます。
- ローカルの ZIP を使う場合は `ARCHIVE_CACHE=/path/to/cache sh ./build.sh` を実行します。ファイル名は `DPF-main.zip`、`puglm.zip`、`plutovg-main.zip` です。[固定版とハッシュ](prepare.py) を一致させてください。
- `ZIG` でコンパイラー、`ZIG_GLOBAL_CACHE_DIR` でキャッシュを指定できます。既定は上記のローカルインストール、続いて PATH 上の `zig` です。
- [Makefile](Makefile) は `SOURCE_DATE_EPOCH` の既定値をこの版の基準日 2026-12-15 00:00 UTC に固定します。別の値を使う場合は新規ビルドの開始時に設定してください。これにより PE のタイムスタンプによる差を避けられます。
- 単体の PE モジュールは `AmpScribe.vst3`、配布用のフォルダーは `dist/AmpScribe.vst3` です。後者の内部は `Contents/x86_64-win/AmpScribe.vst3` です。DAW に設置するのはフォルダー全体です。
- 配布の際は [LICENSE](../LICENSE)、[第三者の表示](../licenses/)、[利用手順](../README.txt) を添えます。デバッグ用ファイル、学習中間物、録音は必要ありません。

## 4. 任意の検証用に実演から係数を生成する

ここからは研究と再現性の確認用です。[固定した科学計算パッケージ](lab/requirements.txt) を使います。仮想環境はシェルを開き直すたびに有効化します。

```sh
python3 -m venv build/venv
. build/venv/bin/activate
python3 -m pip install -r src/lab/requirements.txt
sh ./train.sh --fetch
cmp src/Network.h src/build/Network.h
```

`train.sh` は再学習結果を `src/build/Network.h` に保存し、両方の SHA-256 を表示します。ビルドとテストが使うのは `src/Network.h` です。数値環境によって差が出ても自動で入れ替わりません。モデルを更新する場合は別ブランチで候補を `src/Network.h` にコピーし、推定・実演評価と試聴をやり直します。検証後に配布用の SHA-256、版、測定結果、出典を見直してください。

`--fetch` は Guitar-TECHS の学習用13録音と開発用3録音の必要な ZIP メンバーだけを取得します。取得済みの PCM を検証して再利用します。Range に非対応の環境では、[配布元](https://zenodo.org/records/14963133) から [一覧](lab/recordings.json) にある対象の ZIP を入手し、展開せず同じディレクトリに置きます。

```sh
GUITAR_ARCHIVES=/path/to/zips sh ./train.sh
```

`--fetch` がなければ学習はオフラインです。`LABDATA` でキャッシュを変更できます。既定は `src/build/corpus` です。続くコマンドにも同じ絶対パスを指定してください。特徴量、録音、再学習の結果、個人の音色ファイルはいずれもローカルに置いてください。

## 5. オプションの確認

次の操作は `src` で実行します。ホスト試験には FFmpeg、学習時のキャッシュ、準備済みの DPF、Windows または Wine の画面環境が必要です。

```sh
cd src
mkdir -p build/host
g++ -std=c++17 -O3 render.cpp -o build/render
g++ -std=c++17 -O3 probe.cpp Decode.cpp -o build/probe
python3 demo.py --fixtures build/host
python3 lab/stock_check.py build/host
../build/toolchain/ziglang/zig c++ -target x86_64-windows-gnu -std=c++17 -O1 \
  -Ibuild/deps/DPF/distrho/src/travesty Host.cpp \
  -o build/host/Host.exe -lgdi32 -luser32
cp ../AmpScribe.vst3 build/host/
(cd build/host && wine Host.exe)
```

空のホスト用フォルダーを使います。Windows ではフォルダーごとコピーし、同じ場所から `Host.exe` を実行します。`CheckProtocol` という空ファイルを置くと、プロセッサーとコントローラー、パラメーターの受け渡しと状態復元を個別に調べられます。自作ホストでの確認は、個々の DAW やオーディオ機器での検証と分けて扱ってください。

`build/probe /path/to/guitar.wav` は音源をローカルで解析します。表示にパスが含まれるので、ログを共有する前にファイル名を確認してください。測定用の共有ライブラリを用意したら `python3 lab/stock_check.py build/host --check build/measurements/ampscribe.so` で11回路の結果を照合できます。
