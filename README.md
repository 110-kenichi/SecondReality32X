# SecondReality32X

Second Reality (Future Crew, 1993) のメガドライブ + 32X 移植 (非公式のファン移植、作業中)。
Future Crew・原作者・SEGA とは関係ありません。

現在の段階: DDSTARS 以外の全パートを移植済み。ALKU から ENDSCRL まで通しで動く
(実機 = フラッシュカートで確認しながら作業中)。音楽は MUSIC0 / MUSIC1
(68000 がシーケンス、スレーブ SH2 が PWM で合成)。描画は SH2 2 基で分担。
NTSC 60Hz、320x200 8bpp。

ライセンスは下の「ライセンス」。

作業を引き継ぐときは `docs/HANDOFF.md` から読む。作業ルールは `AGENTS.md`、
設計は `docs/design.md`、移植の計画は `docs/parts.md`、音楽は `docs/sound.md`。

## ビルド

WSL に marsdev (`/opt/toolchains/mars`) を入れて:

```sh
make -j8          # build/sr32x.32x (デモ: START_PART のパートから)
make B=build/test DEFS=-DTESTPAT -j8            # 計測用のテスト画面 (下)
make B=build/p16 DEFS=-DSTART_PART=16 -j8       # 途中のパートから (番号は common/parts.h)
```

## テスト画面 (`-DTESTPAT`) の操作 (パッド 1)

| ボタン | 動作 |
|---|---|
| A | 上下の帯 / N ライン交互 の切り替え |
| 上・下 | 帯: 境界 ±4 ライン / 交互: マスターの行数 ±1 |
| 左・右 | 帯: 境界 ±1 ライン / 交互: スレーブの行数 ±1 |
| B | 負荷 (1 ラインの書き込み回数) 1〜8 |
| C | 負荷の形: P0 均一 / P1 下半分 4 倍 / P2 上半分 4 倍 |
| START | 書き込み方 K0〜K13 (下の表) |

| K | 書き込み方 | 分担 |
|---|---|---|
| 0 | ピクセルごとに色を計算、32bit 書き込み | 2 基 |
| 1 | 単色 32bit | 2 基 |
| 2 | 単色 32bit×8 展開 | 2 基 |
| 3 | 単色 8bit | 2 基 |
| 4 | 単色 16bit | 2 基 |
| 5 | 単色 32bit (K1 と同じループ) で 200 ライン全部 | マスターだけ |
| 6 | 単色 32bit×8 展開 (K2 と同じ) で 200 ライン全部 | マスターだけ |
| 7 | 32X VDP の auto fill (256 ワード × 125 回) | マスターだけ |
| 8 | SH2 DMAC ch0: SDRAM の 1 画面 → フレームバッファ | マスターだけ |
| 9 | SH2 DMAC ch0: SDRAM の 1 ロング (固定) → フレームバッファ | マスターだけ |
| 10 | ピクセルごとに色を計算、フレームバッファへ直接 8bit | 2 基 |
| 11 | 同じ計算を SDRAM の 1 ライン分に作って 32bit でコピー | 2 基 |
| 12 | 同じ計算をオンチップ RAM (キャッシュを 2KB RAM モード) に作って 32bit でコピー | 2 基 |
| 13 | 単色 32bit (K5 と同じループ) で 200 ライン全部 | スレーブだけ (S にはスレーブの PWM 合成の割り込みも入る。4 行目 MIX 参照) |

K8 / K9 では 7 行目に `W` (DMA 開始直後に CPU で回した固定ループの時間) と
`B` (同じループを DMA なしで回した時間) を出す。W ≒ B なら DMA 中も CPU は止まらない。

赤 = マスター SH2 が描いたライン、青 = スレーブ SH2 が描いたライン。

計測表示 (文字は 2 倍の大きさ):
- 1 行目: 分担 (`B 100` = 帯の境界 100、`I 1:1` = 交互)、`W` 負荷、`P` 負荷の形、
  `K` 書き込み方、`V` 1 フレームにかかった VBlank 数 (1 なら 60fps)
- 2 行目: `M` / `S` 各 SH2 の描画時間 (待ち時間は含まない)、`F` 1 VBlank の長さ。
  単位はどれも SH2 の FRT の 1 カウント = 1.39us (φ/32)。NTSC なら F は約 12000。
- 3 行目: 描画時間の 1 VBlank に対する割合
- 4 行目: `MIX` スレーブの PWM 合成 1 バッファ (368 サンプル = 1 フレーム) の時間と割合、
  `MAX` その最大値
- 5 行目: 聞こえている音楽位置 `O` オーダー `R` 行 `Z` Z 値、`U` ミキサーが
  tick 記録を待った回数 (0 のはず)
- 6 行目: `MAX` を出したバッファ。`B` 起動後何個目のバッファか (1 秒に 60 個)、
  `O` `R` そのバッファで合成した音楽位置、`C` その合成の間に割り込んだ CMD
  (68000 からのパケット) の数、`V` そのバッファで鳴らしたボイス数
- 8 行目 `C` / 9 行目 `T`: 1 ボイス 1 バッファ (368 サンプル) を ROM から読んで
  合成する時間。step (1 サンプルで進むバイト数) 1, 2, 4, 10 の順。`C` キャッシュ経由、
  `T` キャッシュスルー。`X` はキャッシュスルーで読む step の下限 (バイト、小数 1 桁。
  0 = 使わない)。
  起動時に 1 回測る。

## ライセンス

- **このプロジェクトのコードと文書** (`sh/`、`md/`、`common/`、`tools/`、`docs/` など。下の起動部分を除く):
  Unlicense (パブリックドメイン相当)。全文は `LICENSE`。
- **原作のデータ** (`assets/` の絵・音楽 MUSIC0/1.S3M・表など): Second Reality (Future Crew, 1993)。
  原作者が 2013 年に https://github.com/mtuomi/SecondReality で Unlicense として公開したもの
  (またはそれを変換したもの)。各フォルダに `UNLICENSE.txt`。
  原作のクレジット: Code Psi, Trug, Wildfire / Graphics Marvel, Pixel, Skaven /
  Music Purple Motion, Skaven / Additional design Abyss, Gore。
- **C++ 版のデータ**: エンドクレジットの絵など、最終版の値の一部は SecondReality++
  (https://github.com/XorJS/SecondRealityPlusPlus) から取るか、それと照合した。Unlicense。
- **起動部分**: `sh/start.s` と `md/start.s` は marsdev (https://github.com/andwn/marsdev) の
  examples/32x-skeleton (Chilly Willy) から派生。MIT License (`tools/marsdev-LICENSE.txt`)。
  `sh/hw.h`・`md/common.h` のレジスタ名・アドレスも同じ skeleton に従う。
- **SEGA のセキュリティプログラム**: `md/start.s` の `_mars_startup_blob` は SEGA の 32X 標準の
  68000 初期化・セキュリティプログラム ("MARS Initial & Security Program")。marsdev と同じく
  そのまま入れている (実機は ROM 0x3F0 にこれが無いと起動しない)。SEGA のもので、
  このプロジェクトの Unlicense の対象外。
- d32xr (Doom 32X: Resurrection) はコメントでハードウェアのレジスタ値・設定順の出典として
  挙げているだけで、コードは含まない。ROM は GCC (marsdev) でビルドし、libgcc をリンクする
  (GCC Runtime Library Exception)。

非公式のファン移植です。Future Crew・原作者・SEGA とは関係ありません。
