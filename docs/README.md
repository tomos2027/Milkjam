# Milkjam / NEOJAM リファレンス

同系統の2機種のBASICリファレンスを格納しています。

| 機種 | HTML | コマンド別ファイル | 内容 |
|---|---|---|---|
| **Milkjam Basic** | [Milkjam.html](Milkjam.html) | [Milkjam-BASIC/](Milkjam-BASIC/) | Raspberry Pi Pico 2 W (RP2350 + WiFi) 版。DVI/NTSC (525ラインインターレース・カラー)/TFT/WEB 4モード (WEB=WiFi AP+ブラウザ表示/入力)、IOTPAD (EJ/PAD.IN)、OLED、WS2812 (WS.LED/WS.MODE/WS.BRIGHTNESS/NEO.*/NEOSCROLL.*/PCA9685/DISTANCE) |
| **NEOJAM** | [NEOJAM.html](NEOJAM.html) | [NEOJAM-BASIC/](NEOJAM-BASIC/) | Waveshare RP2040-Zero (RP2040) 版。NTSCコンポジット専用、WS.LED 0-11、PSG 3声、SDカード |

どちらも IchigoJam BASIC 1.6.1 (4K版) ベースです。
各機種の機器固有の仕様 (ピンマップ・保存スロット・拡張コマンド) は
各ディレクトリの README.md、および各リポジトリの MANUAL_JA.md を参照して下さい。

- Milkjam: https://github.com/tomos2027/Milkjam
- NEOJAM: https://github.com/tomos2027/IchigoJam-RP2040Zero

元となったリファレンス:
- IchigoJam (公式・CC BY): https://ichigojam.net/
- IchigoJam BASIC コマンド一覧 (CC BY 4.0): https://github.com/fu-sen/IchigoJam-BASIC/
