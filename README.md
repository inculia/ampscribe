# AmpScribe

**AmpScribe 1.0.0** は、ギターの録音からアンプの設定を読み取り、自分の弾き方に合わせて調整できる Windows x64 用 VST3 エフェクトです。ギターの直録りに挿すと、アンプ、キャビネット、部屋の響きまでをまとめてかけられます。

![AmpScribe の操作画面。中央に DRIVE と SPARKLE、下に ADVANCED](docs/assets/ai-start.png)

## 使ってみる

1. 直録りのトラックに挿し、**INPUT** で強く弾いても入力が赤に張り付かないように調整します。鍵を閉じると、アンプを替えても入力設定がそのまま残ります。
2. **音源を開く** でギターが単独で聴こえる WAV、FLAC または MP3 を選びます。11回路からアンプを選び、歪みや響きと14帯域の EQ を推定します。
3. **演奏で補正** を押して、強弱をつけて約5秒弾きます。**MATCH** で補正の深さを調整し、さらに詰めたいときだけ **ADVANCED** を開きます。

録音なしでも、US Sparkle のクリーン、EndTone のリズム、Iron Pulse の歯切れのよい低音など、11種類から選べます。解析と演奏は PC 内で完結します。GPU、クラウドサービス、追加のキャプチャや IR は不要です。ミックスからのギター分離機能はありません。

[演奏ガイド](docs/01-playing.md) · [音色を合わせる](docs/02-reference.md) · [全つまみとトラブル対処](docs/03-controls.md) · [技術仕様](docs/README.md) · [11回路の測定と比較](docs/measurements.md) · [変更履歴](CHANGELOG.txt)

## Windows 用 ZIP からインストール

ビルド済みの `AmpScribe-1.0.0-Win64.zip` を使う場合は展開し、`AmpScribe.vst3` フォルダー全体を `C:\Program Files\Common Files\VST3` にコピーします。DAW からプラグインを再スキャンしてください。GitHub の Source code は開発用のソース一式です。配布用 ZIP の作成方法とハッシュの確認方法は [リリース手順](docs/release.md) にあります。

## ソースから作る

最初に Linux 上で `g++` と Python 3.11 以降を用意します。次の2つはネット接続も学習データも不要です。

```sh
sh ./test.sh
python3 docs/tools/check.py
```

このリポジトリには録音、学習済み係数、実行ファイルを収録していません。推定機能を含むビルドには [Guitar-TECHS](https://zenodo.org/records/14963133) の実演とローカル学習が必要です。以下は Linux x86_64、Python 3.12、GNU Make、curl を使う例です。初回の依存関係とデータの取得には通信が発生します。

```sh
python3 -m venv build/venv
. build/venv/bin/activate
python3 -m pip install -r src/lab/requirements.txt
python3 -m pip install --target build/toolchain ziglang==0.13.0
sh ./train.sh --fetch
REQUIRE_NETWORK=1 sh ./test.sh
sh ./build.sh
```

`dist/AmpScribe.vst3` フォルダーを丸ごと `C:\Program Files\Common Files\VST3` にコピーし、VST3 対応の DAW から再スキャンしてください。`REQUIRE_NETWORK` は学習済みニューラルネットを必須にするテスト指定です。テストは通信しません。

- [ビルドとオフラインでの再作成](src/BUILD.md) · [学習方法と限界](src/MODEL.md) · [実演での比較・測定](src/lab/README.md)
- [HTML・PDF の作成](docs/07-development.md) · [動作確認の範囲](docs/08-evidence.md) · [脆弱性の報告](SECURITY.md)

## ライセンス

本体は [ISC](LICENSE) です。ライブラリ、フォント、参照データの条件は [licenses](licenses/) に記載しています。[Guitar-TECHS](licenses/Guitar-TECHS.txt) と評価用の [EGFxSet](licenses/EGFxSet.txt) はいずれも CC BY 4.0 です。再配布の際は該当する表示と変更内容を添えてください。

メーカー公式製品ではありません。製品名と商標はそれぞれの権利者に属します。
