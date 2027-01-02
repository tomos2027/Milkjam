# Milkjam

[English](README.md) | **日本語** | [Manual (EN)](MANUAL.md) | [マニュアル (JA)](MANUAL_JA.md)

NEOJAMとの構成・機能差分は、[../NEOJAM_MILKJAM.md](../NEOJAM_MILKJAM.md) を参照してください。

IchigoJam BASIC 1.6.1 (4K版) をベースにした **Raspberry Pi Pico 2 W (RP2350 + CYW43439 WiFi)** 版です。
WiFi接続・センサー・ThingsBoard送信・OLED表示・SDカードを1枚のPico 2 Wに統合した、IoTスターターキット向けBASICです。

📖 **使い方の詳細は [MANUAL_JA.md](MANUAL_JA.md) (マニュアル) を参照してください**

## ハードウェア
- **Raspberry Pi Pico 2 W** (RP2350A + CYW43439 WiFi、フラッシュ4MB)
- Pico 2 W では **GPIO 23/24/25/29 が内蔵WiFiチップ (CYW43) の接続に使用される**ため、他の用途には使えません (基板LEDもWiFiチップ経由。GP2のLEDマップはそのまま使用可能)
- I2Cセンサー接続: GP4 (SDA) / GP5 (SCL)
- 外部温度センサー DS18B20: GP27 (IN1と共有、`EJ DS18B20 1` で切替)
- OLED (SSD1306 128x64): GP4/GP5のI2Cバスに共有接続 (アドレス 0x3C)
- RTC (DS3231): GP4/GP5のI2Cバスに共有接続
- **SDカード** (FAT32): GP6/8/10/11 + GP7 (検出) — IN3/IN4/OUT1/OUT3/OUT4と時分割共有 (`SDON`/`SDOFF`で切替)
- その他のピン割り当ては IchigoJam_P と同一 (GP26-28はADC使用可)

対応センサー (すべて任意。接続したものだけ自動認識):
BME280 (温度/湿度/気圧) / BH1750 (照度) / LTR390 (照度2/UV) / VL53L0X (距離) / DS18B20 ×2 (防水温度計) / DS3231 (RTC)

## 主な機能

### 表示 (4モード、`SWITCH`コマンドで切替)
| モード | 出力 | ピン | クロック |
|---|---|---|---|
| `SWITCH 0` | **DVI (HDMI)** 720x480p60 (TV互換480p) | GP12-19 (Pico DVI sock) | 270MHz |
| `SWITCH 1` | **NTSCコンポジット** | GP3 (75Ω+560pF外部回路) | 157.5MHz |
| `SWITCH 2` | **TFT液晶 ILI9341 / ST7789 (2.8" 320x240)** | GP12-16 (**HDMIピンと排他**) | 270MHz |
| `SWITCH 3` | **WEB** — NTSC出力継続 + WiFi APでブラウザにも同じ画面 (キー入力も可) | GP3 + WiFi | 157.5MHz |

- `SWITCH 2,1` でTFTを180°回転。`SWITCH 2,<flip>,<type>` の第3引数でパネル種別を指定 (`0`=ILI9341、`1`=ST7789 2.8インチ320x240 (INVONあり)、`2`=ST7789 (INVONなし)、白黒反転する場合は1⇔2で切替)。モードと回転設定・パネル種別はflashに保存され、次回起動時にそのモードで起動する
- **WEB表示モード** (`SWITCH 3`): NTSC出力をローカル表示に継続しつつ、本体がWiFi AP (既定SSID `Milkjam-xxxx`/pass `12345678`、`EJ SETAPSSID`/`EJ SETAPPASS`で変更可) になって `http://192.168.4.1` で**NTSCと同じ画面をブラウザに表示**し、**キー入力もブラウザから**受け付ける。WebSocketで20fpsの行差分転送のためRUN中のアニメーションもライブ表示、白黒/拡大 (VIDEO 1-4) とカラー (VIDEO 9/10の`COLOR`/`PAL`/`ATTR`) をNTSCと同じ見た目で再現。`SWITCH 0-2`へ戻すとAP停止→保存済みSSIDがあれば家のWiFiへ自動再接続 (AP中はThingsBoard/NTP停止、詳細はMANUAL_JA.md 3章)
- HDMI出力はRP2350の**HSTXペリフェラルを直接駆動**する (`src/hstx_dvi.h`、4bppグレースケール・白94%)。PicoDVI (PIO) を使う従来実装はフォールバックとして残してあり、`cmake -DMILKJAM_USE_HSTX=0` でビルドできる (2bpp・白75%)
- **NTSC出力は独自実装ライブラリ ntscv** (`src/video/`、クリーンルーム実装、`docs/ntsc_video_spec.md` 参照)。**525ライン真インターレース (60.0716Hz)** で液晶TVのボブ反転を抑制、PWM+DMA 4チャネルリングで割込み禁止に強く、**カラー表示**に対応 (下記COLOR/VIDEO 9/10)
- **PSG多声サウンド** (AY-3-8910エミュ): core1の専用タイマーで駆動し映像と分離しているため、全表示モードでクリアな音が出る
  - `PLAY "MML1","MML2","MML3"` — 最大3声の同時演奏 (MSX互換MML、`V`音量コマンド対応)
  - `SOUND reg,val` — PSGレジスタ (R0-R13) 直接操作
  - BEEP/単声PLAYは従来どおりPWMトーンモード (ハードPWMのクリアな方形波)
  - ※PicoDVIビルドではHDMI表示中は多声PSGを停止しPWMトーンのみ (NTSC/TFT表示中は3声とも使用可)
- **LCDON / LCDOFFコマンド** (新設): TFT液晶 (GP12-16) はHDMI sock (GP12-19) とピンを共用するため**排他で使用**します
  - `LCDON` — LCDを有効化してLCDモードへ切替。以後 `SWITCH 0` (HDMI) はブロック (メッセージ表示のみ)
  - `LCDOFF` — LCDを無効化 (LCDモード中ならHDMIへ切替)。以後 `SWITCH 2` (LCD) はブロック
  - NTSC (GP3) は排他ピンではないため常に切替可能。初期状態はLCDOFF (DVI/HDMI) で、排他状態と表示モードはflashに保存して再起動時に復元
- **WS.LED** (WS2812B): **公式IchigoJam仕様** — `WS.LED n{,repeat}` で配列[0]からのGRBデータ (最大119個) をn個分送信、出力は **OUT1 (GP8) 固定**。**PIO送信**のため長いLEDテープでも表示やUSBキーボードが乱れない。SDON中はOUT1がSD MISOと共有のため送信をブロック。他のポート (OUT2-6、LED/GP2、OUT9-11) とPico 2 W内蔵LED (CYW43) は `NEO.SETUP` で使用 (NEOポート0=内蔵LED)
- **WS2812拡張命令群** (IchigoJam-RP2040Zero-NTSCから移植): `NEO.BRIGHTNESS` (NEO.*/NEOSCROLL.*出力の全体輝度0-255)、`NEO.*` (ストリップ制御、RGB555パック色・色記号)、`NEOSCROLL.*` (ドットマトリクスのテキストスクロール、IchigoJam 8x8フォント・`NEOSCROLL.CHR`)、`RGB()` (RGB332変換)。詳細は `docs/NEO_JA.md`
- **PCA9685 / DISTANCE**: `PCA9685.SETUP/SETFREQ/PWM` (I2C 16ch PWM/サーボ、`docs/PCA9685_JA.md`)、`DISTANCE(trig,echo)` (HC-SR04超音波距離cm)

### SDカード (`SDON` / `SDOFF`、スロット200-299)
- `SDON` — SDカードを初期化 (FAT32)。共有ピン (IN3/IN4/OUT1/OUT3/OUT4) のI/O命令はブロックされる
- `SDOFF` — SDを解放してI/Oピンを復帰
- `SAVE 200` → P200.IJB (バイナリ) / `SAVE 200,1` → **P200.BAS (アスキー形式・UTF-8、PCと連携可)**
- `LOAD 200` / `LRUN 200` — .IJB優先、なければ.BASを自動判読
- `FILES` — SDON中はSDカードの一覧
- TFT液晶とSPI1を共用するため、SD読み書き中のみ画面更新が一時停止する
- カード検出: GP7 (SDモジュールのCD端子、またはGND直結で常時挿入扱い)

### BASIC (IchigoJam_P 4K版ベース)
- プログラム領域4096バイト、拡張配列変数 [0]-[357]、`IR.IN` / `ENV.IN` 等
- **NTSCカラー表示** (NTSC/WEBモード): `COLOR 前景[,背景]` / `COL` (省略形)、`PAL n,v` (v=RGB332) / `PAL n,r,g,b` / `PAL RESET`、`PAL(n)` 関数、`ATTR x,y,a` / `ATTR(x,y)` 関数 (セル属性: 下位4bit前景/上位4bit背景)
  - `VIDEO 9` — 32x24 16色 / `VIDEO 10` — 42x27 16色 (戻すときは `VIDEO 1`)
  - HDMI/TFTモードでは白黒描画のためこれらのコマンドは値の保持のみ (表示に反映されない)
- **NEC赤外線送信 `IR.OUT`**: `IR.OUT port,data[,repeat]` (data=上位8bitアドレス/下位8bitコマンド)、`IR.OUT port,[n][,repeat]` で `IR.IN` の受信結果を再送。38kHzキャリアはPWM高速モードで生成
- **`PWM port,plen[,period]` 高速モード**: periodに負値で1/48µs単位 (`PWM 5,630,-1260` = 38kHz 50%、赤外線送信と同じ)
- 保存: 内蔵フラッシュ25本 (0-24) / 外部EEPROM (100-131) / **SDカード (200-299)**
- `VER()` = 16130 / `VER(1)` = 9 (RP2350)

### IOTPAD機能 (`EJ`コマンド)
- **WiFi接続**: `EJ SETSSID SSID` / `EJ SETPWD PASS` / `EJ APC` (接続) / `EJ SYNCTIME` (NTP時刻同期+RTCへ自動書込)
- **センサー値取得**: `EJ GETTEMP` 等 (no15dと同じ引用符なし形式が標準。旧引用符・カンマ形式も互換)
- **変数/配列への代入**: `EJ GETTEMP,A` (A=23.5℃なら235) / `EJ GETTIME,[200]` ([200]〜[205]=年/月/日/時/分/秒)
- **PAD.IN**: `PAD.IN [100]` — 全センサー値+RTC時刻を16値の配列へ一括格納
- **ThingsBoard送信**: `EJ SETTOKEN <トークン>` → `EJ SENDTB` (即時) / `EJ SENDTB 60` (60秒ごと自動送信)。WiFi未接続時はRAMキューに貯めて接続後に送信
- **OLED表示**: 5画面 (環境/実験/較正/WiFi状況/バージョン) × 5フォント (`EJ OLEDFONT 0`〜`4`)、`EJ NEXTSCR` で画面切替
- **較正**: `EJ OFFSETTEMP 1.5` 等 (flashに保存され再起動後も維持) / `EJ CALIBEXTTEMP` (自動較正)
- **その他**: `EJ HELP` (全コマンド一覧) / `EJ GETCONF` (総合状態) / `EJ GETALL` (JSON一括取得) / `EJ GETTIME` / `EJ SETTIME 2026-10-14T12:00:00` (JST)

### クイックスタート
```
EJ SETSSID <SSID>
EJ SETPWD <パスワード>
EJ APC            … 接続 (IPアドレス表示)
EJ SYNCTIME       … NTP同期 + RTCへ書込 (以後WiFiなしでも時刻保持)
EJ SETTOKEN <ThingsBoardデバイスのアクセストークン>
EJ SENDTB         … テレメトリ送信 → TB Code:200
EJ SENDTB 60      … 60秒ごと自動送信 (0=OFF)
PAD.IN [100]
? [100],[101],[102],[110],[113]   … 温度/湿度/気圧/年/時
```

## 環境構築
- **CMake**と**GCC** (arm-none-eabi) をインストールする
- **IchigoJam_BASIC** は同梱済みです (コピー不要)
- 以下のライブラリを`Milkjam`ディレクトリ直下に置く
    - **pico-sdk**: https://github.com/raspberrypi/pico-sdk.git 2.3.1 (コミット `079c6f3`) `git submodule update --init --recursive` でサブモジュールも更新する
    - **pico-extras**: https://github.com/raspberrypi/pico-extras.git master (コミット `52fd7a7`)
    - **PicoDVI**: https://github.com/mlorenzati/PicoDVI.git master (動作確認: コミット `9eca921`)
- PicoDVIパッチを当てる (PicoDVIフォールバックビルド `-DMILKJAM_USE_HSTX=0` 時のSWITCHコマンドによるDVI/NTSC/TFT/WEB切替の安定化に必須。HSTX既定ビルドでは未使用だが当てておいても害はない)
    `PicoDVI`ディレクトリで`patches/picodvi_dvi_stop_race_fix.patch`を適用する
    ```sh
    cd PicoDVI
    git apply ../patches/picodvi_dvi_stop_race_fix.patch
    ```
- TinyUSBパッチを当てる (USBキーボード利用に必須)
    `pico-sdk/lib/tinyusb/src/osal/osal_pico.h`の`osal_task_delay()`をbusy loopに置き換える
    ```c
    TU_ATTR_ALWAYS_INLINE static inline void osal_task_delay(uint32_t msec) {
        // sleep_ms(msec);
        uint64_t start = time_us_64();
        while (time_us_64() - start < msec * 1000) {
            ;
        }
    }
    ```
- 以下のパスを通す
    ```sh
    PICO_SDK_PATH=foo/Milkjam/pico-sdk
    PICO_EXTRAS_PATH=foo/Milkjam/pico-extras
    ```

## ビルド
```sh
cd Milkjam
mkdir build
cd build
cmake ..
make
```

- 既定 (HSTXバックエンド、4bppグレースケール): 上記のまま。RP2350 (Pico 2 W) 専用
- PicoDVI (PIO) フォールバック、2bppグレースケールでビルドする場合: `cmake -DMILKJAM_USE_HSTX=0 ..`

`milkjam.uf2`ファイルが作成できたらPico 2 Wに書き込む (BOOTボタンを押しながら接続し、RPI-RP2ドライブへドラッグ＆ドロップ)

## MachiKania BASIC (phyllosoma移植)

[MachiKania Phyllosoma](https://github.com/machikania/phyllosoma) (Katsumi氏のBASICコンパイラ + KenKen氏のLCD/SD/キーボードシステム) を **Milkjam配線 (ILI9341液晶 + SDカードがSPI1共有 + USBキーボード)** 向けに移植したファームウェアを `phyllosoma/` に同梱しています。浮動小数点・クラス・フルエディタ・FatFsを備えたMachiKania BASICを、Milkjamと同じハードウェアで動かせます。

書き込み用UF2 (`dist/`):
| ファイル | 対象 | キーボード |
|---|---|---|
| `machikania-pico2w-kb.uf2` | Pico 2 W | USBキーボード直結 |
| `machikania-pico2w.uf2` | Pico 2 W | PC側シリアルコンソール (USB CDC) |
| `machikania-picow-kb.uf2` | Pico W | USBキーボード直結 |
| `machikania-picow.uf2` | Pico W | PC側シリアルコンソール (USB CDC) |

- ピン割り当てはMilkjam (IchigoJam) ファームウェアと共通: 液晶ILI9341 (GP12-16)、SDカード (GP6/8/10/11、検出GP7)、サウンド出力GP20、I2CセンサーバスGP4/5
- **SDカードは常時マウント** (SDON/SDOFFの概念なし)。`C.LOAD`/`C.SAVE`/`FILES`等を起動直後から使用可能
- **IN()/OUT()の16ビット割り当て** (Milkjam IoTPad準拠。SDが常時使用するピンの代わりに空きピンを割当):

| bit | ピン | 備考 | bit | ピン | 備考 |
|---|---|---|---|---|---|
| 0 | GP27 | IN1 (ADC1) | 8 | GP22 | OUT5 |
| 1 | GP26 | IN2 (ADC0) | 9 | GP21 | OUT6 |
| 2 | GP3 | IN3代替 (USESPI CSと共用) | 10 | GP28 | BTN (ADC2) |
| 3 | GP4 | IN4代替 (I2C SDAと共用) | 11 | GP2 | LED |
| 4 | GP0 | OUT1代替 (UART TXと共用) | 12 | GP20 | サウンド出力と共用 |
| 5 | GP9 | OUT2 | 13 | GP27 | bit0と同一 |
| 6 | GP1 | OUT3代替 (UART RXと共用) | 14 | GP26 | bit1と同一 |
| 7 | GP5 | OUT4代替 (I2C SCLと共用) | 15 | GP9 | bit5と同一 |

- ボタン (`KEYS()`): UP=GP26 / LEFT=GP21 / RIGHT=GP22 / DOWN=GP27 / START=GP9 / FIRE=GP28 (BTN) — GNDに接続したタクトスイッチで使用
- WiFi (上流MachiKaniaと同じWiFi機能) はPico 2 W / Pico Wの両方で使用可

### 制限事項
- 液晶のMISO線がないため、画面色の読み取り (`G_COLOR()`等) は使用不可
- GP6/7/8/10/11はSDカードが常時使用 (IchigoJamファームウェアの`SDON`/`SDOFF`相当の解放は不可)
- `ANA(3)`はGP28 (ADC2) を読む (GP29はCYW43専用のため)。bit12 (GP20) は`PLAY`/`BEEP`と排他
- `USESPI` (SPIクラス) はSD/LCDと同一SPI1バス上で動作 (外部SPIデバイスはSDと同じバス線に接続し、CSのみGP3へ)
- BASICオブジェクト領域は176KB (WiFiスタックとRAMを共用するため)

### ビルド
```sh
cd phyllosoma
# Pico 2 W (RP2350)
mkdir -p build-pico2w && cd build-pico2w
PICO_SDK_PATH=../pico-sdk cmake -DPICO_BOARD=pico2_w -DPICO_PLATFORM=rp2350-arm-s .. && make
# Pico W (RP2040)
mkdir -p build-picow && cd build-picow
PICO_SDK_PATH=../pico-sdk cmake -DPICO_BOARD=pico_w -DPICO_PLATFORM=rp2040 .. && make
```
画面の向き等はSDカード直下の`MACHIKAP.INI`で設定 (サンプル: `phyllosoma/RP2350LCD2/MACHIKAP.INI`。`HORIZONTAL`/`VERTICAL`/`LCD180TURN`/`LCD90TURN`/`LCDINVERT`)。

## ライセンス / license

### IchigoJam本体 / IchigoJam core (IchigoJam_BASIC, src/)
Copyright 2014-2025 the IchigoJam authors. All rights reserved. MIT license.

### 4K版拡張 / 4K version extensions (GivetakeJam_P準拠 / based on GivetakeJam_P)
4K版の拡張機能 (プログラム領域4096バイト化、拡張配列変数、`IR.IN`、`ENV.IN`等) は [GivetakeJam_P](https://github.com/Canon-boy4/ichigojam-firm) を参考にした実装であり、この拡張分は GivetakeJam_P と同じライセンス (MIT license, Copyright 2014-2025 the IchigoJam authors) に従います。

### SDカードドライバ / SD card driver (`src/sd_card.h`)
[Canon-boy4氏 GivetakeJam_P](https://github.com/Canon-boy4/ichigojam-firm/tree/rp2350-16130) (rp2350-16130ブランチ、MIT license) の実装を [IchigoJam-RP2040Zero](../IchigoJam-RP2040Zero) 経由で改変して収録しています。

### NTSC出力コード / NTSC output code (`src/video/`, `src/ntsc/ntsc_compat.h`)
NTSC映像出力ライブラリ ntscv (`src/video/`) は公開規格 (NTSC / SMPTE 170M) と pico-sdk (BSD-3-Clause) の情報のみから新規に記述した独自実装です (PWM+DMAの着想は @lovyan03 氏)。MIT license, Copyright (c) 2026 the IchigoJam-RP2040Zero authors。仕様書は `docs/ntsc_video_spec.md` を参照。

### PSGエミュレーション (`src/psg_emu.h`, `src/psg_mml3.h`)
AY-3-8910 (MSX互換) PSGエミュレーションと3ch MMLパーサー。ベースの IchigoJam_BASIC (MIT) に対する拡張実装で、ライセンスは本体に準じます (MIT license, Copyright 2014-2025 the IchigoJam authors)。

### OLEDフォントデータ / OLED font data (`src/oled_fonts.h`)
OLED表示用フォントデータ (`src/oled_fonts.h`) は [U8g2](https://github.com/olikraus/u8g2) ライブラリ (olikraus, BSD-3-Clause license) のフォントデータを`tools/gen_oled_fonts.py`で変換したものです。

### WS2812 PIOプログラム (`src/ws2812.pio`)
pico-examples の ws2812 プログラム (Copyright Raspberry Pi Ltd, BSD-3-Clause license) を収録しています。

### MachiKania Phyllosoma (`phyllosoma/`)
[machikania/phyllosoma](https://github.com/machikania/phyllosoma) のsnapshotをMilkjam配線向けに改変して収録しています。ほとんどのコードは LGPL-2.1 license (Katsumi/KenKen)、一部のファイルは KenKen氏の独自ライセンス (非商用利用) です。詳細は `phyllosoma/LICENSE` / `phyllosoma/LICENSE.txt` および各ファイルの冒頭コメントを参照してください。

### 利用時の注意 / Notice
- このコードを利用する場合は、それぞれのライセンスを確認して、それぞれのライセンスに従ってください。
- 本リポジトリの内容は、いかなる保証も行うものではありません。利用によって生じたいかなる損害・不利益についても、一切の責任を負いません。

## 商標 / trademark
- IchigoJamは、株式会社jig.jpの登録商標です  (IchigoJam is a registered trademark of jig.jp co., ltd.)
- Raspberry Piは、Raspberry Pi財団の登録商標です  (Raspberry Pi is a registered trademark of Raspberry Pi Foundation)
