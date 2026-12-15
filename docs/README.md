# AmpScribe 1.0.0　演奏ガイドと技術仕様

使い始めは[最初の音](01-playing.md)、録音に近づけるときは[演奏で補正](02-reference.md)、問題が起きたら[設定とトラブル対処](03-controls.md)からご覧ください。短い案内は [README.txt](../README.txt) と [演奏用 HTML](../src/Guide.html) にもあります。

## 目次

PDF は表紙と目次を含む A4 全36ページです。

| ページ | 章 | 内容 |
| --- | --- | --- |
| 3〜6 | [1　ギターをつなぐ](01-playing.md) | インストール、操作画面、11回路の選び方 |
| 7〜11 | [2　音を合わせる](02-reference.md) | 音源を開く、演奏で補正、ADVANCED、A/B、音色の保存 |
| 12〜14 | [3　つまみと対処法](03-controls.md) | 全20項目の範囲、初期値、音が出ないときの確認 |
| 15〜20 | [4　アンプの仕組み](04-dsp.md) | 回路の設計値、歪み、SAG、キャビネット、空間 |
| 21〜24 | [5　解析と補正](05-analysis.md) | 28特徴、分類と回帰、EQ、演奏への適応 |
| 25〜28 | [6　VST3 と保存形式](06-integration.md) | スレッド、識別子、入出力と状態の受け渡し |
| 29〜32 | [7　開発とテスト](07-development.md) | ビルド、録音の分割、学習、測定と試聴の再生成 |
| 33〜36 | [8　検証結果と出典](08-evidence.md) | 実測値、適用範囲、測定の限界とライセンス |

## 関連資料

[11回路の測定と比較](measurements.md) には、周波数・倍音・ノイズへの応答、音色空間、録音との再現誤差、負荷の図と数値をまとめています。[Windows 版の配布手順](release.md) には ZIP と SHA-256 の作成方法があります。

## HTML と PDF の再生成

Linux で Python 3.11 以降、Pandoc、Noto Sans CJK JP を用意します。PDF は Python Playwright と Chromium を使います。リポジトリ直下で実行します。

```sh
python3 docs/tools/check.py
python3 docs/tools/build.py
python3 -m pip install playwright
python3 -m playwright install chromium
python3 docs/tools/build.py --pdf
```

`build/docs/AmpScribe-Guide-ja-1.0.0.html` と `build/docs/pdf/AmpScribe-Guide-ja-1.0.0.pdf` に生成します。`--browser` で Chromium の実行ファイルを指定できます。HTML は図とスクリーンショットを埋め込んでおり、本文はオフラインで読めます。出典とソースのリンクを開くときは通信します。

信号経路や EQ の図を更新する場合は `python3 docs/tools/figures.py` で DSP を測り直してください。回路の詳細な測定と試聴は [AmpScribe Lab](../src/lab/README.md)、Windows 向けの準備は [ビルド手順](../src/BUILD.md) を参照してください。
