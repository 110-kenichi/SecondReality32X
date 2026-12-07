# 引き継ぎ (2026-12-07 時点)

この作業を引き継ぐ人・エージェント (Claude に限らない) が最初に読む文書。
ここと `AGENTS.md` (作業ルール)、`docs/design.md` (設計)、`docs/parts.md`
(パートの計画と状態)、`docs/sound.md` (音楽の仕組み) だけで作業を続けられるように
書いてある。リポジトリの外の文書・会話の記録には頼らない。

## 1. 何を作っているか

Second Reality (Future Crew, 1993、PC/DOS) のメガドライブ + 32X 移植。
NTSC 60Hz、320x200 8bpp。68000 が音楽のシーケンス、スレーブ SH2 が PWM で合成、
SH2 2 基で描画。詳細は `docs/design.md`。

関係するリポジトリ:

| もの | 場所 | 使い方 |
|---|---|---|
| このリポジトリ | https://github.com/110-kenichi/SecondReality32X (非公開、ブランチ `main`) | 作業・push 先 |
| 原作ソース | 公開の Amiga 版リポジトリ https://github.com/110-kenichi/SecondReality-AGA の `reference/SecondReality/` (ローカルでは `D:\OpenCode\SecondReality-A1200`) | 値・処理の根拠 (ファイル名と行番号) |
| C++ 版 | https://github.com/XorJS/SecondRealityPlusPlus (`Parts/...cpp`、`main.cpp`) | 値・処理の根拠 |
| Amiga (A1200) 版 | 上の公開リポジトリの `src/m2/` | 参考実装。性能の工夫と実機で起きたことの記録。数値の根拠にはしない |

**公開の Amiga 版リポジトリに、この 32X 移植の存在が分かる内容を push しない**
(このリポジトリは非公開)。Amiga 版の改善候補は Amiga 版のファイル名と行番号だけで
`SecondReality-AGA/docs/IMPROVEMENTS.md` に書いてある (`docs/amiga-improvements.md`)。

## 2. ユーザーとの進め方

- 返答・報告は日本語。
- 実機確認はユーザーがする。報告には「試す ROM のパス」と「見てほしい点」を書く。
  エージェントは ares での確認と、計測ビルドの数値の読み取りまで。
- 値の根拠 (原作 / C++ 版 / 実測) を必ず示す。タイミングの値を変えるときは
  先に 4 点 (原作 / C++ / 実測と方法 / 案と理由) を示して承認を得る (AGENTS.md)。
- 同じ計測を何度も繰り返す前に、何を確かめるのかを一言説明する
  (説明なしにエミュレータを何度も起動して、ユーザーから問われたことがある)。
- ユーザーが送る写真 (実機の画面) は読んでよいが、縮小 (グレースケール、
  1100px 以下) した写しを 1 回読み、写しは消す。ares のキャプチャは画像として
  読まず、Python で数値に直す (AGENTS.md「画像・スクリーンショット」)。
- push は確認が済んで、ユーザーが求めたとき、または区切りのとき。PR は作らない。

## 3. ビルドと実行

WSL (Ubuntu) に marsdev を `/opt/toolchains/mars` に入れてある。リポジトリの
ルートで (Windows からは `wsl -- bash -c "cd /mnt/d/OpenCode/SecondReality32X && make -j8"`):

```sh
make -j8                                                   # build/sr32x.32x (通しのデモ)
make B=build/p12 DEFS=-DSTART_PART=12 -j8                  # RAYSCRL から始める
make B=build/p12prof DEFS="-DSTART_PART=12 -DPART_PROF" -j8   # 同、計測表示つき
make B=build/p8  DEFS=-DSTART_PART=8 -j8                   # MNTSCRL から
make B=build/p8prof  DEFS="-DSTART_PART=8 -DPART_PROF" -j8
make B=build/p0 DEFS=-DSTART_PART=0 -j8                    # ALKU から
make B=build/p0prof DEFS="-DSTART_PART=0 -DPART_PROF" -j8
make B=build/p2 DEFS=-DSTART_PART=2 -j8                    # PAM から
make B=build/p2prof DEFS="-DSTART_PART=2 -DPART_PROF" -j8
make B=build/p9 DEFS=-DSTART_PART=9 -j8                    # LNS&ZOOM から
make B=build/p9prof DEFS="-DSTART_PART=9 -DPART_PROF" -j8
make B=build/p10 DEFS=-DSTART_PART=10 -j8                  # PLZPART から
make B=build/p10prof DEFS="-DSTART_PART=10 -DPART_PROF" -j8
make B=build/p10st DEFS="-DSTART_PART=10 -DPART_PROF -DPLZ_SELFTEST" -j8  # キューブの asm を C と照合 (3 行目 S 不一致 回数)
make B=build/p10diag DEFS="-DSTART_PART=10 -DPART_PROF -DPLZ_DIAG" -j8   # 64 フレームごとに描き先を FB / SDRAM で交互 (2 行目 F、3 行目 S: 平均 最大 Mマスターの単位数)
make B=build/p13 DEFS=-DSTART_PART=13 -j8                  # 3DSINFLD から
make B=build/p13prof DEFS="-DSTART_PART=13 -DPART_PROF" -j8
make B=build/p13st DEFS="-DSTART_PART=13 -DPART_PROF -DCOMAN_SELFTEST" -j8  # 列の asm を C と照合 (S 不一致 列数)
make B=build/test DEFS=-DTESTPAT -j8                       # テスト画面 (README)
```

- パート番号は `common/parts.h` (例 0 ALKU、2 PAM、5 TUNNELI、8 MNTSCRL、11 MINVBALL、12 RAYSCRL、
  16 ENDLOGO、17 ENDSCRL)。
- DEFS は依存関係に入らないので、DEFS ごとに別の `B=` を使う (または `make clean`)。
- エミュレータ: ares v148 (`D:\OpenCode\tools\ares\ares-v148\ares.exe`)。
  `ares.exe --system "Mega 32X" --no-file-prompt <rom>`。
  画面の保存は `tools/ares-capture.ps1 -Rom <rom> -Seconds N`、解析は
  `tools/analyze_capture.py` などの Python。作業ファイルは `build/` (git 管理外) に置き、
  使い終わったら消す。
  `ares-capture.ps1` は画面上の ares の場所を写す (ares を他の窓で隠さない)。
  以前の PrintWindow は ares に描き直させるので、画面が一瞬暗くなり (ユーザー確認)、
  ときどき真っ黒な画像になった (2026-12-06)。`-PrintWindow` で以前の方法も使える。
- 実機: ユーザーが `build/<名前>/sr32x.32x` をフラッシュカートで動かす。

## 4. 実機の計測 (`-DPART_PROF`)

ares の SH2 は速さが実機と違うので、速さは実機の計測ビルドの表示で判断する。
単位はどれも SH2 の FRT カウント (1.39µs、**12000 ≒ 1 VBlank**)。
パートごとに画面の左上 (RAYSCRL は文字の無い y 135 付近) に出す。

RAYSCRL (`sh/part_rayscrl.c` の PART_PROF 部分):

| 行 | 表示 | 意味 |
|---|---|---|
| 1 | W R S | W フリップ待ち、R もう一方のバッファへの反映、S このフレームのステップ |
| 2 | P O R M F | P 段階、O/R 音楽のオーダー/行、M musplus+32、F フェード |
| 3 | X C M | X S の最大 (12000 未満なら毎フレーム描画)、C 前フレームのログ件数、M 印付けの時間 |
| 4 | T P V | T 最後の scr 全体、P そのうちマスターの分、V スレーブの分 |
| 5 | K L Z F | K マスターのログ件数、L スレーブの件数、Z スレーブの取った単位、F 割り込みが合成したバッファ数 (0 が良い) |

MNTSCRL もほぼ同じ (`sh/part_mntscrl.c` の PART_PROF 部分)。
PAM (`sh/part_pam.c`): 1 行目 D 最後のフレームの展開時間、X その最大、L 予定より
1 回分以上遅れた回数 (0 が良い)。テスト画面の表示は README。

### 細かい最適化のチェック (ユーザー指示 2026-12-06「割り算の処理など、細かい最適化をすることを忘れないように」)

パートを作る・直すたびに次を確かめる。

- `tools/rom-refs.sh [elf]` (WSL) で、SDRAM のコード (RAMCODE) が ROM の関数・表を
  参照していないか。ROM はキャッシュの 1 行の読み込みが遅い (`sh/hw.h`、1 バイト約 1.3 FRT)。
  - libgcc の補助関数 (`__sdivsi3` `__udivsi3` `__ashlsi3_r0` `__ashiftrt_r4_n` など) は
    `sh/sh.ld` で SDRAM に置く (2026-12-06)。それでも割り算は 1 回数十サイクルかかるので、
    ループの中では SH-2 の除算器 `hw_div` (`sh/hw.h`、割り込みで使わないこと) か掛け算に置き換える。
  - 書き込まない表は `const` を外しても GCC が ROM (.rodata) に置く。ループで読む表は `RAMDATA` を付ける。
  - 可変量のシフト (`x << n`、n が変数) は SH-2 では libgcc の呼び出しになる。
  - 残り (2026-12-06): スレーブの単位ループが ROM の `mixer_pending` / `mixer_poll_piece` を呼ぶ。
- 64bit の掛け算・割り算をループに入れない。
- 実機の計測で、ares との比が他の処理より大きい部分は、ROM・フレームバッファ・キャッシュ外れを疑う。

## 5. 現在の状態

### パート (順は `docs/parts.md`)

| パート | 状態 |
|---|---|
| BEGLOGO、ENDLOGO、ENDSCRL、曲の切り替え | 済み |
| MINVBALL、TUNNELI | 済み・実機確認済み |
| MNTSCRL | 済み。2026-12-05 実機で毎フレーム・音も問題なし。ミキサーを変えた (下) 後も 2026-12-06 実機で確認済み |
| RAYSCRL | 済み。消し残りは解消 (ユーザー確認 2026-12-05)。剣の柄が最大の場面の重さを直し、実機 X 9982 (場面) / 10480 (パートの終わり)、F 0、T 2394。2026-12-06 実機で確認済み |
| PAM | 済み・実機確認済み (2026-12-06、`build/p2` / `build/p2prof`) |
| ALKU | 済み・実機確認済み (2026-12-06、`build/p0`)。イントロの文字が止まっている間に一瞬黒くなっていたのは、もう一方のバッファに文字が無かったため。両方のバッファに描いて解消 (7c600e3)。背景は原作どおりラインテーブルでスクロールし (原作の表示開始位置の移動)、毎ステップは文字の行だけ書き直す (実機で描き直しが最大 19000 カウントかかったため、2026-12-06)。実機 (2026-12-06、`build/p0prof`): R 2600、X 6600、S 0 (1 VBlank に収まる)。計測 `build/p0prof`: R 描画、X その最大、A 窓の位置、S 最後のフリップと違うバッファが表示された VBlank 数 |
| LNS&ZOOM | 済み・実機計測済み (2026-12-06、`build/p9` / `build/p9prof`)。PC 上で原作 (レンズ) と C++ 版 rotateC (回転) と毎フレーム一致を確認。ワイプ・レンズ・回転を 2 基で分担、回転の絵はキャッシュを通さず符号つきバイトで読む、フェードはフリップ要求の後に計算。実機: 回転はいちばん縮小で 12000 ぎりぎり手前、拡大中 約 11000、ホワイトアウト中も 12000 未満、12000 を超えた回数 0。計測 `build/p9prof`: 1 行目 D X F U、2 行目 W L R (場面ごとの最大)、3 行目 P (ホワイトアウト) O (12000 超えの回数) |
| PLZPART | 実装済み・実機未確認 (2026-12-06、`build/p10` / `build/p10prof`)。プラズマは表示フレームごとに行の偶奇を交互 + 2px パン、キューブは +2px ずらしを交互 (ユーザー選択「プラズマ A、キューブ A」)。PC 上で原作の asm を再現したモデルと 4008 フレーム (プラズマ 2306 + キューブ 1701) の画素・パレットが一致。キューブの内側ループは SH-2 asm (`tstep_pairs`、`build/p10st` で C と照合し不一致 0)。ares: P 12033、C 11204、O 2 (始まり)。実機 `build/p10diag` (2026-12-06、F = フレームバッファへ / S = SDRAM へ描いた番の 平均 / 最大): 最初 プラズマ F 12810 / 17336、S 12315 / 16661 (書き込みでなく表読みが原因)、キューブ F 9275 / 15473、S 9249 / 14656 → 表を偶奇に分けて 4 列 64 行の帯で描く (d1227be) で プラズマ F 9855 / 13360 → 内側ループを asm (`sh/plz_col.S`、62a4945、p10st で不一致 0) で プラズマ F 9159 / 11931、S 8272 / 11550。キューブ (実機 p10diag、2026-12-06): 最大のフレーム C 999 / U 13426 / W 701 / K 約 10579、平均 C 854 / U 8621 / W 150 / K 約 7881 (C 回転と面、U マスターの描画、W スレーブ待ち、K セル数。U は K にほぼ比例)。ares でセルを描かない版を測ると、行ごとの準備は U の約 1 割。→ 見えないセル (右外) の歩を書き込みなしの asm (`tskip_pairs`)、1 歩の asm を 28→22 命令 (読み込み待ちを消す、swap.b で bh、texel の extu.b を省く: kuva1 は 1..63 を実測) (p10st で C と不一致 0)。ares の U 平均 6860 → 約 6550。実機 (p10diag): 最大 X 16060、最大のフレーム C 803 / U 14071 / W 608 / K 10233、平均 C 872 / U 8472 / W 130 / K 8000 (前と ほぼ同じ: 命令数が主因ではない)。切り分け: `build/p10diag` のキューブは 64 フレームごとにセルの方式を回す (1-3 は絵が正しくない)。2 行目 R と 0-3 の「マスターの U ÷ 千セル」、3 行目 X と 0-3 の U の最大。1 回目 (0 そのまま / 1 テクスチャを読まない / 2 書かない / 3 両方) 実機: R 1120 887 939 816、X 12546 10122 13228 9603 (読み 21%、書き 16%、両方 27%)。2 回目 (0 そのまま / 1 行の準備だけ / 2 右外の歩なし / 3 読まない+書かない) ares: R 859 155 705 687、X 9334 1937 8686 673x。実機: R 1059 336 972 796、X 12242 4555 13376 9908 (行の準備が 32%: 行ごとの割り算 2 回が ROM の __sdivsi3、start_mask / end_mask も ROM)。→ 割り算を除算器 (hw_div)、マスクを SDRAM へ: ares R 793 107 673 598。実機: R 992 327 939 801 (準備はほぼ減らず)。3 回目 (0 そのまま / 1 準備+消去 / 2 準備だけ / 3 何もしない、3 行目は U の平均) ares: R 884 183 182 19、実機: R 971 157 226 21、U 8072 1385 1612 159。注意: 64 フレームごとの切り替えは方式ごとにキューブの大きさの違う時間帯に当たり、セル数に比例しない処理の R は信用できない (準備だけ > 準備+消去)。次に測るなら 1 フレームごとに切り替える。テクスチャのタイル化 (案 C) は 1 セル約 8 命令増えて差し引き遅くなる見込みでやめた。**キューブの速さはペンディング (ユーザー決定 2026-12-06「キューブは一旦ペンディング」)**: 実機の U 平均 8621 → 8072、最大 X は 13000〜15000 (重いフレームは表示が 1 回遅れる。進み方は 70Hz のフレーム数なので速さは変わらない)。計測 `build/p10prof`: 1 行目 A X F U (A このフレームの描画、X 最大)、2 行目 P (プラズマの最大) C (キューブの最大) O (12000 超えの回数) |
| 3DSINFLD | 実装済み・実機未確認 (2026-12-06、`build/p13` / `build/p13prof`)。列ごとに 16bit で直接描画 (`sh/coman_col.S`、2 基で 2 列ずつ)。PC 上で原作 (MAIN.C + THELOOP.INC を x86 のフラグどおり) のモデルと 3403 フレーム一致、固定小数点の整理は全 4444 フレーム × 160 列で同じ行・色。asm は `build/p13st` で C と照合し不一致 0。単体起動 (START_PART 13) では C++ 版どおり開始の音楽待ちをせず、曲が開始オーダーに来たら始める (`demo_first`。待つと約 10 秒遅れた、2026-12-06 実機)。ares: 曲のオーダー 94 付近で約 12000 (最大 12200、約 1 割のフレームが 12000 超え)、その後の区間は約 10900。計測 `build/p13prof`: 1 行目 A X F U、2 行目 O (12000 超えの回数) R (startrise) M (musplus+32)。パートの間で前のパートが残したフレームバッファの切り替えを待つ (`video_flip_settle`、2594960。RAYSCRL の後で裏のバッファが消えていなかった件、実機で解消を確認 2026-12-06)。地形の進む速さ (回転・波): 1 VBlank に 1 歩 = 60 歩/秒 (ユーザー決定 2026-12-06「地形の速さ、60 歩にする」。原作は描画 1 回に 1 歩。startrise と frame は 70Hz のフレームで数える)。実機 `build/p13prof` (2026-12-06): A 31467、X 32572、O 410 (ares の約 2.6 倍)。波の表 (64KB) をキャッシュを通さずに読んでいる (ares で決めた: キャッシュあり 23000、なし 14800)。切り分け `build/p13diag` (`-DCOMAN_DIAG`): フレームごとに表をキャッシュなし (T) / あり (C) で交互に描き、3 行目に T 平均 最大 C 平均 最大。ares: T 11920 12175、C 20066 2xxxx。実機: T 30760 / 32119、C 33697 / 37010 (キャッシュありも重い)。2 回目の `build/p13diag`: フレームごとに 0 そのまま / 1 フレームバッファに書かない / 2 表の 256 バイトだけ読む (キャッシュあり) / 3 両方、3 行目 K (マスターの単位数、80 のうち) と 0-3 の平均。ares: K45 11856 10529 12124 …。実機: K50 31101 29836 15672 約14600 (表の読みが約半分、書き 4%、命令だけで約 14600 = 毎フレームは不可能)。案と見積もり: A W2 を計算で出す (MAIN.C:191-195、WAVE.H の sin で W2DTA.BIN 32768 個すべて一致を確認。レジスタ不足で 1 段約 12 命令増え、31000 → 約 28000)、B 16〜32 列ずつ段ごとに処理してキャッシュに当てる (PC のキャッシュ模擬: 外れ 24000 → 10200 / 8300 回、途中状態の保存が要り asm を大きく書き直し、約 26000)。列の早期終了 (光線が地形の最大より上) は全フレームで 0 回で効果なし。**3DSINFLD の速さは保留 (ユーザー決定 2026-12-06「保留にして JPLOGO に進む」)**。 | |
| JPLOGO | 実装済み・実機計測済み (2026-12-07、`sh/part_jplogo.c` + `sh/jp_line.S`、`build/p14` / `build/p14prof` / `build/p14st`)。原作 JP.C + ASM.ASM + ZOOM.INC。ZOOM.INC の拡大ルーチン (a = 140..244 の偶数ごと) を `tools/make_data.py jp_zoom` で記号実行し、画素 32..287 → 行バイトの表にした (簡単な式は無い。どのルーチンも 32..287 を必ず書くことを確認)。縦は他の 400 ライン絵と同じ 2 行のボックスフィルタで 200 行 (`jp_picture`)、表示行 oy = 原作の行 2 oy (スライド中は行テーブルで start/2 + oy、doit では行 b>>1 を a の表で拡大)。y1..y2 の外は黒の行を指す。バッファごとに行の (行, ルーチン) を覚え、変わった行だけ描く (原作の lasty / lasts と同じ)。ルーチンが書く範囲 (16 画素単位) だけ書き、前のルーチンとの差分だけ 0 にする。2 基で 8 行ずつ。doit の最初の waitb は音楽待ちの間のフレームも数える (DISINT.ASM:161-181 copperframecount、C++ main.cpp:144-170 も同じ)。単体起動 (START_PART 14) は C++ 版どおり音楽待ちをしない。PC の検査 (原作のモデル、16bit の表、ZOOM.INC の表で 2 oy 行を作る) で全 738 フレーム一致 (2 基の分け方を乱数にしても一致)。`build/p14st` (`-DJP_SELFTEST`) で asm と C の行を比較、ares で 26426 行不一致 0。SIN1024.INC は JPLOGO のもの (256 番が 255、DOTS / C++ 共通表は 256)。setpalarea(…,0,256) は 512 バイト = 色 0..169 と 170 の赤緑 (BEG と同じ)。行 184 の色 65 (白) は原作どおり絵の右端に 1 列出る。ares 計測 (`build/p14prof`、1 行目 A X F U、2 行目 O L(描いた行) T(frame) M、3 行目 D(行の計算) W(描画) S(行テーブル) K(マスターの単位)): 全行が変わるフレームで A 約 5400 (W 約 4500、L 186)、落ち着くと 約 950。実機 `build/p14prof` (2026-12-07): X 9911 (最大でも 1 VBlank = 12000 未満)。SDRAM が足りないため表・ジョブ・キーは part_work に置いた (マスターのスタックの余り 約 1.8KB、以前 2.5KB)。 |
| CRED | 実装済み・実機計測済み (2026-12-07、`sh/part_cred.c`、`build/p19` / `build/p19prof`)。原作 CREDITS/MAIN.C、文字と絵は C++ 版の最終版 (CREDITS_MAIN.cpp の W32 PORT CHANGE の文字、CREDITS_MAIN_Data.cpp の 21 枚 = `assets/credits/credits_pics.bin`。リポジトリの PICS/*.LBM と MAIN.C は古い版)。フォントは FONA.INC (C++ credits_font と同じ値) の 32 行を 2 行平均 (切り上げ、ALKU と同じ) で 16 行にし、fonap / fonaw は MAIN.C init と同じ走査を `tools/make_data.py cred_font` で前計算 (データ 43 = 絵、44 = フォント)。表示行 r = 原作 400 ラインの行 2r (JPLOGO と同じ): 上半分は絵の行 r、下半分は文字の行 i = 2r-200-v のフィルタ行 i>>1 (行テーブル)。画像行: 0..99 絵 (h が変わったバッファだけ描き直す。0..3 バイトずらした 4 つの写しから 32bit で読む)、100..199 文字 (1 画面に 1 回、両バッファ)、200 黒。1 waitb = 1 歩 (7/6)。画面ごとの準備 (パレット・文字・絵) の時間は数えない (BEGLOGO と同じ)。最後の out の状態は 1 歩表示してから次の画面の黒。PC の検査 (C++ の reconstitute_split を 320x400 で作り 2r 行 / 文字は 2 行平均で比較) で全 7602 歩・全フレーム一致 (呼び出しの歩数を変えても一致、パレットも 21 回一致、行・位置をずらす変異は検出)。ares (`build/p19prof`、1 行目 A X F U、2 行目 O P(画面番号) S(行テーブル)): 絵を描き直すフレームで A 約 3660、X 3663。実機 `build/p19prof` (2026-12-07): 処理落ち無し、X 3000〜4000。 |
| TECHNO | 実装済み・実機未計測 (2026-12-07、`sh/part_techno.c`、`build/p6` / `build/p6prof`)。原作 KOE.C + KOEA.ASM + KOEB.ASM + POLYCLIP.ASM、C++ 版 KOE.cpp。原作のタイミング (CRTC 開始は waitb で取り込み、パン・パレット・VRAM はフレーム終わりの値、waitborder は waitb の前に音楽の行を読む) を再現。PC の検査 (原作モデルとの比較、scratchpad の tehost。リポジトリには無い) で全 5516 フレーム一致、2 基の分け方を乱数にしても一致。既知の違い: フラッシュ 4 フレームのプレーン 3 の残り帯 (最大 8 列 / 2 行) を 0 にしている。バーは単位 (8 行) ごとに辺の一覧を作り、単位の最初の行から逆数で x を求めて歩き、トグルのある範囲の long だけ読む (`doit_unit`)。内側ループは `.techno_hot` (ROM、`sh/sh.ld`) から part_work に写す (1640 バイト、呼び出し無し)。ares (`build/p6prof`、1 行目 A X F U、2 行目 O(12000 超え) D(段階) E(辺の数)): 干渉円 X 8393、バー A 約 10000〜16500、F 0。実機の値が必要 |
| PANIC | 実装済み・実機未確認 (2026-12-07、`sh/part_panic.c`、`build/p7`)。SHUTDOWN.C の各 70Hz フレーム F の画面を F だけから作る (表示行 r = 原作のダブルスキャンの行 r)。絵は TECHNO と同じ TROLL のデータ。ares で白い 1 フレームと潰しを確認。単体起動では 68000 の起動中の背景色 (灰) が色 0 (0x0000) の所に見える |
| DDSTARS 以降 | 未着手 |

### 最近の変更 (新しい順)

| コミット | 内容 |
|---|---|
| ef906b6 | ALKU: 背景をラインテーブルでスクロール。終わりに通常の配置へ戻す (`video_std_lines`) |
| 7c600e3 | ALKU: 絵が変わったら両方のバッファに描く (実機で止まった文字が一瞬黒くなった) |
| d0a303f | RAYSCRL: 項目でなく文字の画素をログに記録し、反映時にページの値 (今の窓か、前の窓 prevwin) で書く。項目ごとの値の保持をやめた |
| 872b60b | split.h: スレーブが単位の合間に音の 1 片 (64 サンプル) を合成 (`SPLIT_MIX`、マスターに 4 単位以上残っているとき) |
| d17d2fb | スレーブのループ: ジョブを先に、合成は 64 サンプルずつ (`mixer_poll_piece`)。`mixer_poll` は廃止 |
| 49ceebb | Amiga 版の改善候補を公開リポジトリへ (`docs/amiga-improvements.md`) |
| 5d21c78 / fd49eb3 | 32X のフレームバッファは 1 バイトの 0x00 書き込みを無視する。RAYSCRL は色 0 を未使用の色番号 181 (ZERO_IDX、RGB は色 0 の写し) で書く |

### 実機で分かった、エミュレータでは分からないこと

AGENTS.md に詳しい。要点:
- VDP の auto fill は 256 ワードの区切りをまたがない (ares はまたぐ)。
- フレームバッファへの 1 バイトの 0x00 書き込みは無視される (ares も同じ。
  `md/m32x/bus-internal.cpp`)。
- ROM を毎フレーム大量に読むと非常に遅い。表は SDRAM に作り直す。
- スレーブの合成がジョブの途中に割り込むと、マスターが待つ。

### PC での検証 (リポジトリに入っていない)

RAYSCRL の「変わった画素だけ書く」方式は、PC 上で `sh/part_rayscrl.c` を
スタブ (`hw.h`、`split.h`、`mixer.h` などの PC 版) と一緒にコンパイルし、
原作どおり毎回全項目を書く参照 (WATER/ROUTINES.ASM putrouts1 と DEMO.PAS:183-185 の
move) と毎フレーム画面を比べて確かめた (スレーブの取る単位や遅れて来るジョブは
乱数で変える。色 0 と 181 は同じとみなす)。この仕組みはリポジトリに無いので、
同じ方式を変えるときは作り直す必要がある。リポジトリに入れるのは今後の課題。

## 6. 次にやること

1. TECHNO の実機計測: バーが X 25000 弱 (2026-12-07 実機)。切り分け用 `build/p6diag` (`-DTECHNO_DIAG`、3〜5 行目に B P W K R / e f g h / J M L N) の実機の値待ち。PANIC (`build/p7`) の実機確認。PLZPART (`build/p10prof`) と 3DSINFLD (`build/p13prof`) の実機計測。次は DDSTARS / JPLOGO … (`docs/parts.md` の順)。

未解決 (2026-12-06、ユーザー報告): 実機で、高音で長く伸びるシンセストリングス
(MUSIC0 の HiStrings、ステップ 3.8〜5.0) のループ点あたりでプツプツ鳴る。ALKU と ENDSCRL で
聞こえる。素材のループはつながっている (ループの終わりの後ろに始まりと同じ 12 サンプル)。
PC の基準レンダリングでも折り返しに段差は無い。ループの折り返しは C++ 版 (st3play WRAP_LOOP) と
同じ「長さ分だけ戻す」に直した (16667b0) が、効果は未確認。疑い: 高い音で ROM を飛び飛びに
読むので合成が遅れる。`build/p0prof` の左上 F U M (M = 1 バッファの合成の最大、12000 で
1 VBlank) の実機の値が未取得。ユーザーの指示で一旦保留して次へ進んだ。

既知の小さな点: MNTSCRL で背景 + 値がちょうど 128 になる画素が 1 つあり得る
(色番号の折り返し)。目に見える問題は報告されていないので変えていない。
