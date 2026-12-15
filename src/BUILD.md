# Windows x64 VST3 のビルド

[演奏者向けの手順](../README.txt) / [学習の仕様](MODEL.md) / [測定と試聴](lab/README.md)

## 1. 最小の確認

Linux x86_64、POSIX sh、Python 3.11 以降、GNU Make、C++17 対応の g++ が前提です。以下はリポジトリ直下から実行します。

```sh
sh ./test.sh
python3 docs/tools/check.py
```

`test.sh` は `src/build/Network.h` を検出すると推定器を含めてコンパイルします。係数がない場合も、アンプ、スペクトル解析、音色の入出力、補正、回路切替をテストします。推定器のテストを必須にするには `REQUIRE_NETWORK=1` を設定します。テストはデータを取得しません。製品ビルドは係数がないとエラーで停止します。

## 2. 実演から係数を生成

検証した構成は Python 3.12、[固定した科学計算パッケージ](lab/requirements.txt)、Zig 0.13.0 です。以下では初回取得に curl と通信を使います。仮想環境はシェルを開き直すたびに有効化します。

```sh
python3 -m venv build/venv
. build/venv/bin/activate
python3 -m pip install -r src/lab/requirements.txt
python3 -m pip install --target build/toolchain ziglang==0.13.0
sh ./train.sh --fetch
REQUIRE_NETWORK=1 sh ./test.sh
```

`--fetch` は Guitar-TECHS の学習用13録音と開発用3録音の必要な ZIP メンバーだけを取得します。取得済みの PCM を検証して再利用します。Range に非対応の環境では、[配布元](https://zenodo.org/records/14963133) から [一覧](lab/recordings.json) にある対象の ZIP を入手し、展開せず同じディレクトリに置きます。

```sh
GUITAR_ARCHIVES=/path/to/zips sh ./train.sh
```

`--fetch` がなければ学習はオフラインです。`LABDATA` でキャッシュを変更できます。既定は `src/build/corpus` です。続くコマンドにも同じ絶対パスを指定してください。特徴量、録音、係数、個人の音色ファイルはいずれもローカルに置いてください。

## 3. VST3 を作る

```sh
sh ./build.sh
```

[prepare.py](prepare.py) が DPF、Pugl、PlutoVG の固定版 ZIP を取得し、SHA-256 と展開先を検証して `src/build/deps` に展開します。VST3 のバス交渉、パラメーター、状態復元、エディターなどに対する調整もこのスクリプトに集約しています。適用箇所を見つけられない場合は停止します。dr_libs とサブセット済みフォントはソースに含まれます。

- ローカルの ZIP を使う場合は `ARCHIVE_CACHE=/path/to/cache sh ./build.sh` を実行します。ファイル名は `DPF-main.zip`、`puglm.zip`、`plutovg-main.zip` です。[固定版とハッシュ](prepare.py) を一致させてください。
- `ZIG` でコンパイラー、`ZIG_GLOBAL_CACHE_DIR` でキャッシュを指定できます。既定は上記のローカルインストール、続いて PATH 上の `zig` です。
- [Makefile](Makefile) は `SOURCE_DATE_EPOCH` の既定値をこの版の基準日 2026-12-15 00:00 UTC に固定します。別の値を使う場合は新規ビルドの開始時に設定してください。これにより PE のタイムスタンプによる差を避けられます。
- 単体の PE モジュールは `AmpScribe.vst3`、配布用のフォルダーは `dist/AmpScribe.vst3` です。後者の内部は `Contents/x86_64-win/AmpScribe.vst3` です。DAW に設置するのはフォルダー全体です。
- 配布の際は [LICENSE](../LICENSE)、[第三者の表示](../licenses/)、[利用手順](../README.txt) を添えます。デバッグ用ファイル、学習中間物、録音は必要ありません。

## 4. オプションの確認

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
