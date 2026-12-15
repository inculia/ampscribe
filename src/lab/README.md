# AmpScribe Lab

Windows 用プラグインを読み込まず、同じ C++ 実装を Linux で測定します。通常の測定では [配布用の係数](../Network.h) を使います。モデルの再生成は [BUILD.md](../BUILD.md)、推定方法は [MODEL.md](../MODEL.md) にあります。通常の演奏でこのディレクトリのプログラムが実行されることはありません。

## 前提と手順

Linux x86_64、Bash、g++、[固定版の Python 環境](requirements.txt)、Noto Sans CJK JP を使います。最初にリポジトリ直下で `sh ./build.sh` を完了してください。以下はその仮想環境で実行します。

```sh
cd src
python3 lab/corpus.py --fetch
python3 lab/corpus.py --verify
sh ./generate.sh
sh ./generate.sh --test
bash lab/reproduce.sh
```

全測定には下記の外部ソフトを先に用意してください。ネット接続を使うのは `corpus.py --fetch` だけです。ダウンロード済みの ZIP がある場合は `--fetch` を `--archives /path/to/zips` に置き換えられます。配布元の byte range 取得が使えないときも完全な ZIP を使ってください。`LABDATA` の既定は `src/build/corpus` です。

- [recordings.json](recordings.json) は配布元、ZIP 内の位置、検査値、用途を記したメタデータです。ダウンロードした波形を保存する場所は Git の対象外です。[corpus.py](corpus.py) は ZIP メンバー、WAV と取り出した PCM を照合し、重複を拒否します。
- `generate.sh --test` は `build/holdout.txt` に評価用の特徴を作成します。学習側の `parts.txt` とは別ファイルです。`train.py` はこの評価ファイルを読みません。
- `reproduce.sh` は新しい `build/measurements` に出力します。再実行は `bash lab/reproduce.sh build/second-run` のように別の出力先を指定します。`VST_MODULE` は Windows 用の内部モジュールを指定するための環境変数です。測るのはサイズと SHA-256 です。
- 基本測定だけなら下記の短い手順を利用できます。`--fetch`、外部アンプと測定用のホストは不要です。`src` で実行します。

```sh
mkdir -p build/basic
g++ -std=c++17 -O3 -shared -fPIC -I. lab/bridge.cpp -o build/basic/ampscribe.so
LAB_PLUGIN="$PWD/build/basic/ampscribe.so" python3 lab/test_lab.py
python3 lab/probes.py build/basic/ampscribe.so build/basic
python3 lab/noise.py build/basic/ampscribe.so build/basic/noise.csv
```

## 実演の切り分け

|区分|Guitar-TECHS|EGFxSet|
|---|---|---|
|学習|P3 の 01〜09、P1 の PalmMute、Vibrato、Set2_Maj7、D（13 DI）|なし|
|開発|P3 の 10、P1 の Set4_maj、Bendings（3 DI と対応マイク）|Bridge の6音 × 4条件|
|最終評価|P3 の 11・12、P2 の Set1_min、PalmMute、Vibrato、E（6 DI と対応マイク）|Neck と Bridge-Middle の各6音 × 4条件|

- [Guitar-TECHS](https://zenodo.org/records/14963133) の[表示と変更内容](../../licenses/Guitar-TECHS.txt)。P3 は録音が独立し、同じ演奏者の別曲を含みます。P2 は未知の演奏者です。
- [EGFxSet](https://zenodo.org/records/7044411) の[表示と変更内容](../../licenses/EGFxSet.txt)。実機ペダルで処理された6弦の単音を、弦番号の奇偶で3音ずつにまとめて比較します。各音は配布元で正規化済みです。ピックアップ、録音、弦とフレットの組を開発と評価で分けました。スピーカーを通さないペダルの出力は通常のギターアンプより広帯域なので別集計です。

## 独立した比較用アンプ

評価だけに使う外部ソフトは Debian 13 の `caps` 0.9.26-1（Tim Goetze、GPL-3.0-or-later）と `guitarix-lv2` 0.46.0+dfsg-1（Guitarix developers、主に GPL-2.0-or-later）です。これらの本体、コード、キャビネットデータは製品にも学習にも含めません。`rigs.py` はこの版のみに対応し、LADSPA と LV2 のポート番号を固定しています。別の版を指さないでください。システム標準のパスは `/usr/lib` で、別の場所に展開する場合は `RIG_LIB` と `LD_LIBRARY_PATH` を設定します。

|Debian 配布ファイル|SHA-256|
|---|---|
|[caps](https://deb.debian.org/debian/pool/main/c/caps/caps_0.9.26-1_amd64.deb)|`5bd4e783ece1c4cde097dd77b2ee8992af60b2881528b68b0602f702f4bec3cf`|
|[guitarix-lv2](https://deb.debian.org/debian/pool/main/g/guitarix/guitarix-lv2_0.46.0+dfsg-1_amd64.deb)|`37c9e8c5745123e54c6b67f3f9553a8b89d238f8e7eae9dfc03219a6add14835`|

`rigs.py` に入力ゲイン、低域カット、ペダル、アンプ、スピーカーと各つまみを固定しました。Glass、Warm、Edge、Vintage、British、Boutique、HotStack、Modern、Djent、Fuzz、Deep Fuzz（図の K）、Metal、Blues、Jazz の14設定は試験で狙った音色を表します。実機やジャンルの正解ラベルには使いません。

## 比較の読み方

1. `cases.py` が素材を6.5秒に統一します。直録りのピークは 0.251。録音ペア間の時間差だけを GCC-PHAT で一度推定し、全方式で同じ整列を使います。ソフト処理、同時録音マイク、実機ペダルを区別します。
2. `same` は演奏 A の処理済み音を読み込み、`cross` は同一設定の別演奏 B を読み込みます。どちらも演奏 A を鳴らし、正解は A の処理済み音です。異なる音程そのものを誤差にしません。マイクでは同じ演奏者と録音条件の組を採用しました。機材設定が別テイクで完全に同一とは限りません。
3. `bridge.cpp` は製品の DSP と解析器を測定用の共有ライブラリとしてビルドします。`import` では解析と設定生成を行い、`play` では実際の Take バッファに5秒録音し演奏補正を行います。64サンプルずつ処理し、実機と同じプリセット形式を経由します。測定値は左右出力の平均です。
4. `metrics.py` は各出力を同一 RMS にし、60〜8000 Hz の 512、2048、8192 点 Hann、50% 重複で比較します。主指標 MR は各解像度でのスペクトル収束誤差と自然対数振幅の平均絶対差の和を平均した値です。LSD は各時刻の dB 差の二乗平均平方根を平均します。両者の床は参照最大振幅の −60 dB、有効フレームは参照最大エネルギーの −40 dB 以上です。14帯域列は出力から正解を引いた符号付き dB 差、band はその絶対値の平均です。
5. harm は DI の自己相関が高いフレームで推定した基音と第2〜8倍音の相対振幅の平均絶対差です。多声音の厳密な倍音分析には使えません。env は10 ms RMS の誤差、attack は立ち上がり30 ms、decay はその50〜250 ms後のレベル変化の誤差です。音符の重なりを含みます。推定条件を満たさない欄は欠測です。小さいほど良い指標です。
6. `gaps.py` は開発用各3秒について、全機種の素の音、補正 EQ、キャビネットのカットオフ ±1500 Hz と EQ 再計算の結果を比較します。これは原因を探る診断です。最良値を選ぶため評価対象の音を見られる条件であり、自動推定の成績とは別です。
7. `probes.py` と `rig_probes.py` の定常信号、`noise.py` の白色・ピンクノイズは数値測定専用です。学習や試聴には使用しません。白色・ピンクの各4系列を同じ波形のまま −48、−30、−18 dBFS RMS にし、500 ms後から4秒を8192点 Hann、50% 重複で Welch 推定します。H1 は Sxy/Sxx の帯域内入力電力重み付き実効値、MSC は二乗コヒーレンスの帯域内平均です。中心0の行は60〜8000 Hz全体。それ以外は1/3オクターブです。residual は出力電力のうち線形伝達で説明できない割合です。非線形、時変動、窓の影響を含むため THD と区別します。sd は4系列の標本標準偏差です。

## 出力を確認する

- `raw/accuracy-dev.txt`、`raw/accuracy-test.txt` は製品と同じ C++ 側での回路推定とつまみの平均絶対誤差です。
- `raw/test.csv` は 102 組 × 2 条件 × 2 段階で408行です。`raw/drop-test.csv` は Prism OD、Iron Pulse、Fuzz Bloom が選ばれたケースを1回路ずつ、または3回路まとめて候補から外し、代替回路で回帰と補正を再計算します。`masked` は元々ほかの回路が選ばれた組を含めた全体平均です。分類器と学習データは共通です。
- `space.py` は回路の特性を標準化して主成分分析と近傍比較を行います。`figures.py` は音色空間、周波数、ノイズ、倍音、入力レベル、再現誤差、負荷の図を生成します。先に `summary.py` で検査と集計を済ませます。`TT_RESULTS` に出力ディレクトリを指定すれば既存の測定から再生成できます。
- `raw/performance.csv` ではネイティブ処理の経過時間、CPU 時間、Linux プロセスの最大常駐メモリを区別します。`summary.py` はキーの重複、比較ペアと件数を検査し、誤差と速度を集計します。結果を比較するときは機材、コンパイラー、CPU の割り当て、同時実行の有無を記録してください。
- `raw/gaps.csv`、`raw/swap.csv`、`raw/shortlist.csv` は開発データの診断です。回路ごとの推定正解率と最終レンダーの近さは別々に見ます。各奏者や設定を共有するので、行数を独立した被験者数として扱えません。

## 実演で聴き比べる

全測定後、`src` で実行します。FFmpeg、MP3 エンコーダー、Python Playwright と Chromium が必要です。

```sh
lib=build/measurements/ampscribe.so
python3 lab/listen.py build/listen --lib "$lib"
python3 lab/listen.py build/listen --lib "$lib" --compare
python3 lab/listen.py build/listen --html build/listen.html --di-zip build/DI.zip
python3 lab/test_player.py build/listen.html
```

実演10種類を原音と11回路で聴けます。さらに6例で、直録り、お手本、読込直後、演奏補正後を比較します。合計144クリップです。HTML は音声を埋め込み、ネット接続なしで動作します。合成測定信号は含めません。配布する際は [Guitar-TECHS のクレジットと変更表示](../../licenses/Guitar-TECHS.txt) を残してください。
