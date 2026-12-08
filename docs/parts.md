# パートの移植計画

原作のパート順は `reference/SecondReality/MAIN/U2.ASM:60-90` (exe 名) と
`:789-907` (実行順)。番号は `common/parts.h` (A1200 版 `src/m2/parts/scenes.c` と同じ)。

## 移植の順番 (軽いものから)

音楽が MUSIC0 のパートを先に進める。MUSIC1 のパート (GLENZ 〜 JPLOGO) は、
マスター → 68000 の曲切り替え (MUSIC1 を ROM に入れる、BEGLOGO の後に
MUSIC1 をオーダー 0 から、U2.ASM:806-821) を作ってから。

| 順 | パート | 理由 |
|---|---|---|
| 1 | BEGLOGO | 静止画 + パレットフェード。**済み** (`sh/part_beglogo.c`) |
| 2 | ENDLOGO | 静止画のフラッシュ / フェード + 音楽マーカー待ち。**済み** (`sh/part_endlogo.c`、`make DEFS=-DSTART_PART=16` で単体確認) |
| 3 | ENDSCRL | 縦スクロール。**済み** (`sh/part_endscrl.c`)。縦横とも 2x2 の平均 (フィルタ縮小、2026-12-05 ユーザー指示)。`-DSTART_PART=17` |
| 4 | (曲切り替え) | MUSIC1 を ROM へ、マスター → 68000 の曲指定。**済み** (docs/sound.md) |
| 5 | MINVBALL | 512 ドット。**済み・実機確認済み (2026-12-05)** (`sh/part_minvball.c`、`-DSTART_PART=11`)。床は VDP フィル、ドットはバイト書き込み (疎なので 32bit 詰めは不要)。ares の計測 (`-DPART_PROF`): 計算 約 1900、床 約 1640、ドット 約 3290 FRT カウント (1 VBlank = 12000) |
| 6 | TUNNELI | ドット + 表。**済み・実機確認済み (2026-12-05)** (`sh/part_tunneli.c`、`-DSTART_PART=5`)。毎フレーム VDP フィルで消して描き直し。パート間の読み込み時間は原作ソースに無いので入れていない |
| 7 | RAYSCRL / MNTSCRL | RAYSCRL **済み** (`sh/part_rayscrl.c`、`-DSTART_PART=12`)、MNTSCRL と同じ方式 (文字の動いた画素だけ・2 基)。2026-12-05 実機: 色 0 の 1 バイト書き込みが無視されて文字が残った件を修正 (色番号 181 で書く、消し残り解消をユーザー確認)。全項目を走査する版は X 11820 + R 2702 と 1 VBlank を超えた。d0a303f (画素をログ、反映時にページの値で書く) で X 9982 (柄が最大の場面) / 10480、F 0。**実機確認済み (2026-12-06、柄の場面も滑らか。ユーザー「済んでいる」)**。MNTSCRL **済み・実機確認済み (2026-12-05、毎フレーム描画、音の途切れ・雑音・テンポ変化なし。ユーザー「MNTSCRL はこれで完了」)** (その後ミキサーを 64 サンプルずつの合成に変えた後も、2026-12-06 実機で確認済み) (`sh/part_mntscrl.c`、`-DSTART_PART=8`)。2 基の SH2 で仕事を単位 (MNTSCRL は文字窓の 32 画素、RAYSCRL も文字窓の 32 画素、反映はログ 32 件) に分け、マスターは前から・スレーブは後ろから取る (`sh/split.h`)。ジョブの始めに両方がキャッシュを捨てて表をキャッシュ経由で読む。音声合成は 64 サンプルずつ、スレーブのジョブの後と単位の合間 (`sh/mixer.c`、`SPLIT_MIX`)。配置表は開始時に SDRAM の表へ (ROM を描画中に読むと 1 秒 1 回まで落ちた)。値が変わった画素だけ書いて番号を記録し、フリップ後にもう一方のバッファへその画素だけ写す (Amiga 版の範囲転送は、chunky の 32X では変わった画素だけの方が少ない) |
| 8 | PAM | 差分アニメ (OUT.ANI 325 KB) + 白フェード。**済み** (`sh/part_pam.c`、`-DSTART_PART=2`、ares で各フレーム・明るさが原作と一致 2026-12-06)。**実機確認済み (2026-12-06、p2 / p2prof ともユーザー「OK に見えた」)** |
| 9 | ALKU | 400 ライン、テキストのフェード + 横スクロール。**済み** (`sh/part_alku.c`、`-DSTART_PART=0`、2026-12-06 ares で文字の位置・背景のスクロール位置を確認)。実機確認済み (2026-12-06。静止中は両方のバッファに同じ絵を描く)。文字は縦 1/2 (2 行の段階の平均、0.5 は切り上げ) |
| 10 | LNS&ZOOM / PLZPART / 3DSINFLD | ピクセル演算の重いもの。LNS&ZOOM **済み・実機計測済み (2026-12-06、12000 超え 0 回)** (`sh/part_lens.c`、`-DSTART_PART=9`、2026-12-06)。PC 上で原作 LENS (レンズ、ワイプ) と C++ 版 rotateC (回転) と毎フレーム画面が一致。原作との違い: レンズの消しは lens4/dorow3 の代わりにそのバッファの前回のレンズ範囲を絵から戻す、回転は縦 2 倍をラインテーブルで行う。PLZPART **実装済み・実機未確認** (`sh/part_plz.c`、`-DSTART_PART=10`、2026-12-06)。PC 上で原作 (PLZ.C / PLZA.ASM / VECT.C / PLZFILL.C) の再現モデルと毎フレーム一致。原作のコッパーが毎リトレースで交互に見せる 2 枚 (プラズマ: 奇数行 / 2px ずらした偶数行、キューブ: 4px セルを +2px ずらしたページ) を、表示フレームごとに交互に作る (ユーザー選択「プラズマ A、キューブ A」)。終わりの条件は C++ 版 (curpal==4)、getspl の丸めは原作 (floor)。3DSINFLD **実装済み・実機未確認** (`sh/part_coman.c` + `sh/coman_col.S`、`-DSTART_PART=13`、2026-12-06)。PC 上で原作 (MAIN.C + THELOOP.INC) のモデルと毎フレーム一致。vbuf を使わず、各列を毎フレーム下から書き、その上を 0 にする (原作でも見える範囲で前のフレームの画素は残らないことを PC で確認) |
| 11 | DDSTARS / JPLOGO / PANIC / CRED | 特殊な画面 (分割・ラッチコピー・行ズーム)。JPLOGO **実装済み・実機計測済み (X 9911、2026-12-07)** (`sh/part_jplogo.c` + `sh/jp_line.S`、`-DSTART_PART=14`、2026-12-07)。PC 上で原作 (JP.C、ZOOM.INC を記号実行した表) のモデルと毎フレーム一致。CRED **実装済み・実機計測済み (X 3000〜4000、処理落ち無し)** (`sh/part_cred.c`、`-DSTART_PART=19`、2026-12-07、C++ 版のモデルと毎フレーム一致、ares X 3663)。PANIC **実装済み・実機未確認** (`sh/part_panic.c`、`-DSTART_PART=7`、2026-12-07)。原作 SHUTDOWN.C の 70Hz フレームごとの画面 (白い背景の 1/2、1/8、11 段の潰し、線、点の明滅、sleep(1)) を、絵を 1 回描いて行テーブル・予備の 1 行・パレットだけ変えて再現。終わりに U2.ASM:830-849 の musplus 待ち |
| 12 | TECHNO / U2A / U2E / GLENZ | ポリゴン系。TECHNO **実装済み・実機未計測** (`sh/part_techno.c`、`-DSTART_PART=6`、2026-12-07)。PC 上で原作 (KOE.C + KOEA/KOEB/POLYCLIP.ASM) のレジスタの反映時刻まで再現したモデルと全 5516 フレーム一致 (2 基の分け方を乱数にしても一致)。干渉円は c3 の絵 + オーバーレイのビット列 (`tools/make_data.py techno_c3 / techno_ov`、データ 45〜48) から毎フレーム窓を描き直す。バーは各ページの 4 枚分の平行四辺形のパラメータを持ち、表示するフレームごとに 8 行単位で 2 基が描き直す (辺のトグル → 左から XOR 塗り)。内側ループは `.techno_hot` (ROM) から part_work に写して実行 (SDRAM に RAMCODE の余裕が無い)。原作との違い: フラッシュの 4 フレームで原作のプレーン 3 に前のフレームから残る帯 (最大 8 列 / 2 行) はここでは 0。ares (`build/p6prof`、1 行目 A X F U、2 行目 O D(段階) E(辺の数)): 干渉円 X 8393、バー A 約 10000〜16500 (重いフレームは 12000 超え。ares は SDRAM 書き込みを重く見ている疑い)。GLENZ **実装済み・実機未確認** (`sh/part_glenz.c`、2026-12-08、原作のモデルと主ループの全フレーム一致、`docs/HANDOFF.md`)。U2A / U2E **実装済み・実機未確認** (`sh/visu.c` + `sh/part_u2.c`、`-DSTART_PART=1` / `18`、2026-12-08、塗りは 2 基で 8 行単位)。マスターが塗り、スレーブが座標計算と音 (AGENTS.md) |

## パートごとの表

画面: 原作の画面。400 ラインのものは 1 行おきに 200 ラインにする
(`tools/make_data.py convert_picture_400`、A1200 版 lbm2raw.py と同じ最近傍)。
データ: 原作ディレクトリの主なファイル (バイト数は reference の実ファイル)。
A1200: 再利用できる A1200 版のコード (`SecondReality-A1200/src/m2/parts/`)。
処理の計算部分は使えるが、描画 (プラナー / c2p / Copper) は書き直し。

| # | パート | 原作ソース | 画面 | 主なデータ | 処理の種類 | A1200 |
|---|---|---|---|---|---|---|
| 0 | ALKU | ALKU/ | 320x400 Mode X + CRTC スクロール | HOI.U 128,784 / FONA.UH 45,784 | 背景横スクロール + テキスト XOR フェード | alku.c |
| 1 | U2A | VISU/ (U2A) | 320x200 4 ページ | VISU.LIB 100,421、U2ABG.UH 64,784 ほか | ポリゴン (面塗り / Gouraud) | u2a.c |
| 2 | PAM | PAM/ | 320x200 | PRAX4.FLI 335,476 | FLI 再生 + パレットフェード | pam.c |
| 3 | BEGLOGO | BEG/BEG.C | 320x400 | SRTITLE.UP 44,575 | 静止画 + パレットフェード | image.c |
| 4 | GLENZ | GLENZ/ | 320x200 chunky | FC.UH 64,784、背景 65 KB | 透明ポリゴン (XOR 合成) | glenz.c |
| 5 | TUNNELI | TUNNELI/ (Pascal) | 320x200 chunky | TUNNEL.DAT 35,328 / SINIT.DAT 12,292 | ドット | tunnel.c |
| 6 | TECHNO | TECHNO/ | Mode X ページ + CRTC | TROLL.UP 70,718、円 32 KB | 干渉円 / ワイヤー / 画像 | techno.c |
| 7 | PANIC | PANIC/ | 320x400 + ラッチコピー | MONSTER.U 64,000 | 画像のロール / メルト | panic.c |
| 8 | MNTSCRL | FOREST/ | 320x200 chunky | 背景 64,778、POS 75 KB | オフセットリスト + 加算マスク | forest.c |
| 9 | LNS&ZOOM | LENS/ | chunky + Mode X 回転 | LENS.U 64,000、表 35 KB、パス 19 KB | レンズ + 回転ズーム | lens.c |
| 10 | PLZPART | PLZPART/ | Mode X | PSINI/LSINI.PRE 各 33,793 | プラズマ + テクスチャキューブ | plasma.c, plzcub.c |
| 11 | MINVBALL | DOTS/ | 320x200 chunky | 実行時生成 | 512 ドットの物理 | dots.c |
| 12 | RAYSCRL | WATER/ | 320x200 chunky | 背景 65 KB、WAT 74 KB | オフセットリスト | water.c |
| 13 | 3DSINFLD | COMAN/ | Mode X | W1DTA/W2DTA.BIN 各 65,536、COMBG.UH 32,768 | 生成ループ (5,228 行) | sinus.c, theloop_*.c |
| 14 | JPLOGO | JPLOGO/ | 320x400 + 行ズーム | ICEKNGDM.UP 58,566 | 回転シリンダー | jplogo.c |
| 15 | DDSTARS (隠し) | DDSTARS/ | 2 プレーン OR | TEXTS.16 16,064 | 3D 星 + テキスト | ddstars.c |
| 16 | ENDLOGO | END/ | 320x400 | PIC.UH 45,884 | 静止画のフラッシュ / フェード | end.c |
| 17 | ENDSCRL | ENDSCRL/ | 640x400x16 | FONA.UH 45,784 | 縦スクロール | scroll.c |
| 18 | U2E | VISU/ (U2E) | 320x200 4 ページ | 42 オブジェクト | ポリゴン | u2e.c |
| 19 | CRED | CREDITS/ | 320x200 4 ページ + line compare | PIC*.LBM 21 枚 (各 15〜17 KB) + FONT | 分割画面 + パン | credits.c |

注意 (A1200 の記録 `reference-prefinal`): reference のソースは最終版の少し前。
CREDITS などは最終版と違う。違いがある所は C++ 版 (`XorJS/SecondRealityPlusPlus`)
の `W32 PORT CHANGE` や `*_Data.cpp` を見る。

## ROM の見積り

32X の ROM は SH2 から 4 MB (0x02000000〜0x023FFFFF)。68000 は先頭 512 KB だけ
(曲のヘッダとパターンはここに入れる、`docs/sound.md`)。

| 中身 | おおよそ |
|---|---|
| プログラム + 目録 | 0.3 MB |
| MUSIC0 (変換後) | 0.53 MB (原作 S3M 391,312) |
| MUSIC1 | 原作 S3M 600,860 → 変換後 0.8 MB 前後 (見込み) |
| PAM の FLI | 0.33 MB |
| 静止画・背景・表 (上の表の合計) | 約 1.5 MB |

合計 3.5 MB 前後で 4 MB に収まる見込み。超える場合は画像を圧縮して SH2 で展開する。

## パートの土台 (`sh/demo.c`)

- `common/parts.h`: パート番号、`START_PART` (どこから始めるか)、
  パートごとの曲の開始オーダー (A1200 版 main.c `start_pos` と同じ)。
- `sh/demo.c`: マスター SH2 のパート進行。VBlank ごとに 70Hz のステップ数
  (`acc += VBlank数 × 7; steps = acc / 6`、70/60 = 7/6) を `frame(steps)` に渡す。
  `frame` が 1 を返したら次のパート。未移植のパートで止まる (画面はそのまま、音楽は続く)。
- 実行順は `PART_RUN_ORDER_INIT` (U2.ASM:789-911。…JPLOGO, U2E, ENDLOGO, CRED, ENDSCRL)。
- 音楽位置の待ちは「到達または通過」: `demo_mus_reached(order,row)`、
  原作の `dis_musplus()` は `demo_musplus()` (DIS/DISINT.ASM:242-282) と `demo_musplus_reached()`。
- `demo_dac[768]`: 原作の VGA DAC (0..63) をそのまま持ち、`demo_dac_upload()` で
  32X のパレット (5bit = 値 >> 1) へ。パレット計算は原作の式のまま書ける。
- 音楽: 68000 が起動時に `start_order[START_PART]` から鳴らす (`md/main.c`)。
  パートの間の曲の切り替えは `demo_music()` (U2.ASM restartmus、docs/sound.md)。
