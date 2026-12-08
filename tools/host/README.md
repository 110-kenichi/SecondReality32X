# PC 上の照合用ハーネス

パートの SH2 コード (`sh/part_*.c`) を PC (WSL / Linux の gcc) でそのまま
コンパイルし、原作の処理を写したモデルと全フレームを比べるプログラム。
ハードウェアのレジスタ・VDP・スレーブとの分担は各ディレクトリの `*.h`
(スタブ) と `harness.c` が受け持つ。

## 使い方

WSL で、リポジトリのどこからでも:

```
bash tools/host/coman/run.sh
```

- `run.sh` は `sh/` の現在のソースを `work/` (git 管理外) に写してから
  コンパイルする (写すのは、ソースの `#include "demo.h"` などがここの
  スタブを見つけるため)。
- ROM を読むもの (データ・表を ROM から取る) は `build/pN/sr32x.32x` を使う。
  先に `make B=build/pN DEFS=-DSTART_PART=N` でビルドしておく。
  別の ROM は `ROM=... bash tools/host/X/run.sh`。
- データは `assets/` から `prep.py` が作る (sin.bin、circle.bin、
  font32.bin、W1DTA/W2DTA.BIN)。lens と glenz は原作のソースを読む:
  `SR_REF` (既定 `/mnt/d/OpenCode/SecondReality-A1200/reference/SecondReality`)。
- 共通の処理は `common.sh`。

## 一覧と期待する結果 (2026-12-08 に確認)

| ディレクトリ | パート | 比べるもの | 結果 |
|---|---|---|---|
| `alku` | ALKU (0) | 原作モデルの画面 (歩数の並び 2 種) | `bad 0`、`end layout diff 0` |
| `lens` | LNS&ZOOM (9) | 原作モデル、ゆらぎ 0 / 1、分担の乱数 | `bad 1 (P3 1)`: P3 の最初のフレーム (vbl 1027) だけ 25480 px 違う。以前から同じ結果 |
| `plz` | PLZPART (10) | 原作モデルの画面・DAC、キューブの頂点 | `frames differing 0`、`vertices differing 0` |
| `rayscrl` | RAYSCRL (12) | putrouts1 の写し、1/2 VBlank の乱数、分担の乱数 | `ok=1` (`scr` が比べた回数) |
| `coman` | 3DSINFLD (13) | 原作モデル (C 経路の coman_run)、分担の乱数 | `frames differing 0, pixels 0` |
| `coman-model` | 3DSINFLD | 原作 / C++ のモデル、案 B の列順 (`fast.c`)、キャッシュ模擬 (`sim.c`、`csim.c`) | 計測用 (ROM 不要) |
| `jplogo` | JPLOGO (14) | 原作モデル、分担の乱数 | `frames differing 0, pixels 0` |
| `cred` | CRED (19) | 原作モデル (絵と 32 行のフォント) | `differing frames 0 pixels 0 palette bad 0` |
| `techno` | TECHNO (6) | VGA を模した原作モデル (KOE.C、KOEA/KOEB.ASM) | `frames differing 0`。`./run.sh all` で全変種 |
| `u2` | U2A / U2E (visu.c の塗り) | 旧版と新版の区間コード (スナップショット) で同じ乱数の多角形 3000 フレーム | `SAME` |
| `glenz` | GLENZ | 原作モデル (`orig.h`) 単体: 変化量、16bit の桁あふれ (frame 667) | 計測用 |

`u2` の `oldsec.c` / `newsec.c` は `sh/visu.c` そのものではなく、塗りを
書き換えたときのスナップショット。`sh/visu.c` を変えたら `newsec.c` を
写し直して比べる。
