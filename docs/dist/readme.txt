Second Reality - unofficial Mega Drive + 32X port
=================================================

Future Crew's PC demo "Second Reality" (Assembly 1993), ported to the
SEGA Mega Drive / Genesis with the 32X from the original source code
released in 2013. This is an unofficial fan port; see LICENSE.

Original demo by Future Crew (code: Psi, Trug, Wildfire; graphics:
Marvel, Pixel, Skaven; music: Purple Motion, Skaven). The port is
released under the Unlicense, like the original source.
Source: https://github.com/110-kenichi/SecondReality32X

Requirements
------------
- Mega Drive / Genesis with the 32X (NTSC, 60 Hz), or a flash cartridge
  that runs 32X ROMs. Tested on real hardware with a flash cartridge.
- Emulators: tested with ares v148 (system "Mega 32X"). Emulators do not
  reproduce the real hardware's speed.

Files
-----
  sr32x.32x       the demo ROM (3.6 MB)
  LICENSE         licence (Unlicense)
  readme.txt      this file

Running
-------
Copy sr32x.32x to the flash cartridge (or open it in the emulator). The
demo runs from the start (ALKU) to the end scroller (ENDSCRL) without
input. Music: the 68000 plays the original S3M songs, the slave SH2
mixes them to the 32X PWM.

Known limitations
-----------------
- 320x200 in 256 colours as the original. The parts that were 320x400
  on the PC are shown at half height (two lines filtered into one).
- The original ran at 70 Hz; the port moves at the same speed on a
  60 Hz screen (7 steps every 6 frames).
- Some parts take more than one frame to draw (U2E, TECHNO, the PLZ
  cube); they show fewer frames per second, the music stays in time.
- The hidden part (DDSTARS) is not ported.

Licence
-------
The port's code: Unlicense. The demo's data: Future Crew's 2013 release,
Unlicense. Some final-release data from SecondReality++ (Unlicense). The
start-up code is derived from marsdev's 32x-skeleton (MIT). The ROM holds
SEGA's standard 32X 68000 security program, which the hardware needs to
boot; it is SEGA's and not covered by the Unlicense. Details: README.md
in the source repository.

------------------------------------------------------------------------
日本語
------------------------------------------------------------------------
Future Crew の PC デモ「Second Reality」(Assembly 1993) を、2013 年に
公開された原作のソースコードからメガドライブ + 32X へ移植した非公式版です。
Future Crew・原作者・SEGA とは関係ありません。

必要なもの
- メガドライブ + 32X (NTSC 60Hz) と、32X の ROM を動かせるフラッシュ
  カートリッジ。実機で確認しています。
- エミュレータは ares v148 で確認しています (実機の速さは再現しません)。

ファイル
- sr32x.32x   デモの ROM (3.6 MB)
- LICENSE     ライセンス (Unlicense)
- readme.txt  このファイル

最初 (ALKU) から最後 (ENDSCRL) まで操作なしで通しで動きます。
DDSTARS (隠しパート) は移植していません。重いパート (U2E、TECHNO、
PLZ のキューブ) はコマ数が落ちますが、音楽と動きの速さは変わりません。

ライセンス: 移植のコードは Unlicense。データは Future Crew の 2013 年の
公開物 (Unlicense)。起動部分は marsdev 32x-skeleton 由来 (MIT)。ROM には
32X の起動に必要な SEGA のセキュリティプログラムが入っていて、これは
SEGA のもので Unlicense の対象外です。
