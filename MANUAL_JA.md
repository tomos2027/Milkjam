# Milkjam マニュアル / Manual

[English](README.md) | [日本語](README_JA.md) | [Manual (EN)](MANUAL.md) | **マニュアル (JA)**

Milkjam (IchigoJam BASIC 1.6.1 4K版ベース / Raspberry Pi Pico 2 W) の使用マニュアルです。
セットアップ方法は [README_JA.md](README_JA.md) を参照してください。

## 目次
1. [ハードウェア](#1-ハードウェア)
2. [起動と診断](#2-起動と診断)
3. [表示出力 — SWITCH / LCDON / LCDOFF](#3-表示出力--switch--lcdon--lcdoff)
4. [SDカード — SDON / SDOFF](#4-sdカード--sdon--sdoff)
5. [EJコマンドリファレンス](#5-ejコマンドリファレンス)
6. [PAD.IN — センサー値の一括取得](#6-padin--センサー値の一括取得)
7. [EJ代入形式](#7-ej代入形式)
8. [OLED画面リファレンス](#8-oled画面リファレンス)
9. [ThingsBoard連携ガイド](#9-thingsboard連携ガイド)
10. [BASICプログラムサンプル](#10-basicプログラムサンプル)
11. [WS2812 LED / NEO.* / PCA9685 / DISTANCE](#11-ws2812-led--neo--pca9685--distance)
12. [トラブルシューティング](#12-トラブルシューティング)

---

## 1. ハードウェア

### ピン割当 (Raspberry Pi Pico 2 W)

| 機能 | GP | 備考 |
|---|---|---|
| **DVI (HDMI) 出力** | **GP12-19** | Pico DVI sock (SWITCH 0、720x480p60) |
| **TFT液晶 ILI9341 / ST7789 (2.8" 320x240)** | **GP12-16** | SCK=GP14、MOSI=GP15、CS=GP13、DC=GP16、RESET=GP12 (SWITCH 2、パネル種別は `SWITCH 2,<flip>,<type>` で指定、**HDMIピンと排他** → LCDON/LCDOFFで管理) |
| NTSCコンポジット出力 | GP3 | IchigoJam_Pと同一 (75Ω+560pFの回路でビデオ端子へ) |
| **SDカード (FAT32)** | **GP6/8/10/11 + GP7** | CS=GP6、検出=GP7、MISO=GP8、CLK=GP10、MOSI=GP11 (IN3/IN4/OUT1/OUT3/OUT4と時分割共有、SDON/SDOFFで切替) |
| I2Cバス (センサー・OLED・RTC) | GP4 (SDA) / GP5 (SCL) | 3.3V、プルアップは基板側または内蔵 |
| 外部温度センサー DS18B20 | GP27 | IN1入力と共有 (`EJ DS18B20 1` で切替、要4.7kΩプルアップ) |
| 基板LED | GP2 | 心拍表示 (約1Hz点滅=正常稼働、約8Hz高速点滅=ハードフォルト) |
| **WiFiチップ (CYW43) 専用** | **GP23/24/25/29** | **他の用途には使用不可** (Pico 2 W固有の制約) |
| USBキーボード | Type-Cポート直結 | USBホスト |
| UART (診断出力) | GP0 (TX) | 115200bps (書込・診断用) |

WS.LED (WS2812B): 公式IchigoJam仕様 (`WS.LED n{,repeat}`、OUT1/GP8固定、配列[0]からGRB 3要素/LED、最大119個)。PIO送信のため表示やUSBキーボードは乱れません。OUT1 (GP8) はSDのMISOと共有のため、SDON中の送信はブロックされます。他のポートは `NEO.*` を使用して下さい。

### 対応センサーとI2Cアドレス

すべて任意接続。起動時に自動認識し、UARTに`PW: xxx OK/FAIL`を出力します。

| センサー | アドレス | 測定値 | 備考 |
|---|---|---|---|
| BME280 | 0x76 | 温度 / 湿度 / 気圧 | |
| BH1750 | 0x23 | 照度 (lux) | |
| LTR390 | 0x53 | 照度2 (lux2) / UV (cps) | |
| VL53L0X | 0x29 | 距離 (cm) | ToFレーザー測距 |
| DS3231 | 0x68 | RTC (時刻) | **電池バックアップ推奨** (NTP同期後、WiFiなしでも時刻保持) |
| SSD1306 OLED | 0x3C | 表示 (128x64) | 同一I2Cバスに共有接続 |
| DS18B20 ×2 | — (OneWire) | 外気温1 / 外気温2 | GP27、防水プローブ、4.7kΩプルアップ |

### 基板固有の注意
- Pico 2 Wの基板LED (GP25) はWiFiチップ経由のため直接GPIO操作禁止。GP2のIchigoJam互換LEDを使用
- WiFi使用時はCYW43ファームウェア(~226KB)がフラッシュを消費、WiFi用RAMとして~28KB追加使用
- Pico 2 Wのフラッシュは4MB。BASIC保存領域 (25本) と設定はフラッシュ末尾に配置
- GP26-28はADC (ANA()命令) として使用可

---

## 2. 起動と診断

### 起動シーケンス
1. タイトル表示: `Milkjam 1.6.1 (IchigoJam BASIC by jig.jp)`
2. WiFi初期化 (約1〜2秒、表示は維持)
3. SSID保存済みなら自動接続開始 (安定後約3秒でNTP同期、成功でRTCへ書込)
4. センサー/OLED初期化 (1秒ごとに定期読み取り開始)

### UARTハードフォルト診断 (GP0 TX、115200bps)

通常の起動・WiFi・センサー・PSG診断ログは出力しません。ハードフォルト時だけ次を出力します。

| メッセージ | 意味 |
|---|---|
| `HF core=0 pc=... cfsr=...` | ハードフォルト発生時のレジスタダンプ (詳細はトラブルシュート) |

### LED診断
| 動作 | 意味 |
|---|---|
| 約1Hzの点滅 | 正常稼働 (NTSCモード時) |
| 約8Hzの高速点滅 | ハードフォルト (UARTダンプを確認) |
| 点灯しない | core0停止または起動失敗 |

---

## 3. 表示出力 — SWITCH / LCDON / LCDOFF

### 4モード映像出力 (`SWITCH`)

| コマンド | 出力 | 接続先 | 動作クロック |
|---|---|---|---|
| `SWITCH 0` | DVI (HDMI) 720x480p60 (TV互換480p) | GP12-19 (Pico DVI sock) | 270MHz |
| `SWITCH 1` | NTSCコンポジット | GP3 (75Ω直列+560pF対地GND) | 157.5MHz |
| `SWITCH 2` | TFT液晶 ILI9341 (SPI) | GP12-16 (**HDMIと排他**) | 270MHz |
| `SWITCH 3` | **WEB** — NTSC出力を継続しつつブラウザにも同じ画面を表示 | GP3 + WiFi AP | 157.5MHz |

- `SWITCH` (引数なし) — 次のモードへトグル (DVI→NTSC→TFT→WEB→DVI。ブロック中のモードはスキップ)
- `SWITCH 2,1` — TFTを180°回転 (`SWITCH 2,0` で通常向きに戻る)
- `SWITCH 2,<flip>,<type>` — TFTのパネル種別を指定する (第3引数): `0`=ILI9341 (既定)、`1`=ST7789 2.8インチ320x240 (INVONあり)、`2`=ST7789 (INVONなし)。**flashに保存**され、起動時にも同じパネルで初期化する。TFTモード中に変更すると即座に再初期化する。表示が白黒反転する場合は `1` と `2` を切り替える (例: `SWITCH 2,0,1`)
- モードと回転設定・パネル種別は**flashに保存**され、次回起動時にそのモードで起動する
- NTSC/WEBモードはCPUが157.5MHz駆動のため、BASICの実行速度は270MHzモードより遅い
- TFTモードは差分更新のため、静止画中はSPIバスに触れない (表示はDVIと同じ白黒2色)
- **TFTとSDカードはSPI1を時分割共有**します。SDON中も画面更新は継続し、SD転送実行中の瞬間のみ画面更新が止まります (SDOFFでSDセッション終了)

### WEB表示モード (`SWITCH 3`) — ブラウザで表示・入力

NTSCコンポジット出力はそのままテレビに表示され続け、同時に本体がWiFiアクセスポイント
(親機) になってWebサーバーを起動します。スマホ/PCのブラウザで `http://192.168.4.1` を開くと
**NTSCと同じ画面**が表示され、ブラウザからのキー入力がそのままBASICに入力されます。

```
SWITCH 3            … NTSC出力継続 + AP起動 + Webサーバー起動
                      → 画面に2行で表示されます:
                        WEB AP:Milkjam-xxxx
                        URL http://192.168.4.1
(スマホのWiFi設定で Milkjam-xxxx に接続、パスワードは初期値 12345678)
(ブラウザで http://192.168.4.1 を開く)
SWITCH 3 (再入力)    … 稼働中でもAP名とURLを再表示します
SWITCH 0 〜 2       … AP+Webサーバーを停止。保存済みSSIDがあれば家のWiFiへ自動再接続
```

- 画面転送はWebSocket (20fps、行差分)。`RUN`中のアニメーションもテレビと同じようにライブ表示され、
  `INKEY()`での入力やESCキー (`Escape`) でのプログラム停止もブラウザから可能
- 対応表示: `VIDEO 1〜4` (白黒/拡大) + `VIDEO 9`/`VIDEO 10` (カラー、`COLOR`/`PAL`/`ATTR`)。
  拡大 (VIDEO 3/4)・画面反転・カーソル点滅 (挿入/上書きモード) もNTSCと同じ見た目で再現
- キー対応: 文字/`Enter`/`Backspace`/`Tab`/`Esc`/矢印/`Home`/`End`/`PageUp`/`PageDown`/`Insert`/`Delete`/
  `Ctrl`+英字 (`Ctrl+X`=行削除) / `F1〜F10` (本体のUSBキーボードと同じ機能)。スマホは画面下の
  ボタン (ESC/矢印/ENTER) とタップで出るソフトキーボードで入力
- **コードペースト**: 画面下の `[PASTE]` ボタン (PCは`Ctrl+V`でも可) でテキスト欄を開き、プログラム
  (行番号付きリスト等) を貼り付けて `[送信]` → 1行ずつIchigoJamに入力される (約0.12秒/行、進捗表示、
  送信中は`停止`で中断)。かな変換モード中でもコードはそのまま入力され、かな・全角文字はスキップ。
  貼り付けた行はその場で実行される (行番号行はプログラムに保存)
- **接続が止まる/切れる場合 (PC側の設定)**: LinuxのWiFi省電力 (power_save) やNetworkManagerの
  バックグラウンドスキャンにより、接続中でも通信が数秒停止したり切断されることがあります。
  PC側で省電力を無効にしてください (デバイスは10秒監視で死んだ接続を自動回収し、再接続後に復帰します):
  ```sh
  iw dev wlan0 set power_save off   # インターフェース名は iw dev で確認
  ```
- 画面下の `[再接続]` ボタンでWS再接続、`[再読み込み]` ボタンでページ再読み込みができます。
  接続状況はステータス表示 (`connected t=XXs rx=.. f=.. m=.. p=.. r=.. e=.. tx=.. up=..`) で確認できます
  (`t`=ページ表示からの経過秒、`rx/f/m/p/r`=受信メッセージ数、`e`=解析例外、`tx`=送信フレーム数、
  `up`=デバイス起動時間 — `up`が小さい値に戻ったらデバイスが再起動しています)
- 同時に接続できるのは1クライアント (**後から接続したブラウザが優先**、先の接続は切断されます)。
  切断時は自動再接続 (1.5〜8秒のバックオフ)。画面下の`[再接続]`/`[再読み込み]`ボタンで手動復旧も可能
- AP中はインターネットに接続できないため、ThingsBoard送信/NTP時刻同期は停止します
  (`SWITCH 0〜2` に戻すと自動再開)。`EJ APC` は「AP Mode Active」と表示されて実行されません
  (APを止めるには `SWITCH 0〜2` に戻すか `EJ APD`)
- AP設定は `EJ SETAPSSID` / `EJ SETAPPASS` で変更できます (flash保存、次回のAP起動から有効)

### HDMI/LCDピン排他 (`LCDON` / `LCDOFF`)

TFT液晶 (GP12-16) はDVI (HDMI sock、GP12-19) と**ピンを共用**するため、誤ったモードに切り替えて
信号を流さないよう**排他で使用**します (安全担保)。排他状態と表示モードはflashに保存され、再起動後も維持されます。
初期状態 (flash未設定) は**LCDOFF**で、DVI (HDMI) で起動します。

| コマンド | 動作 |
|---|---|
| `LCDON` | **LCDを有効化**してLCD (TFT) モードへ切り替える。以後 `SWITCH 0` (HDMI) への切替を**ブロック** |
| `LCDOFF` | **LCDを無効化**する (LCDモード中はHDMI (DVI) へ切り替わる)。以後 `SWITCH 2` (LCD) への切替を**ブロック** |

- ブロックされた切替を実行すると、画面にメッセージを表示して切替を行いません (プログラムは継続):
  - LCDON中の`SWITCH 0` → `HDMI disabled (LCDOFF to use)`
  - LCDOFF中の`SWITCH 2` → `LCD disabled (LCDON to use)`
- **NTSC (GP3) は排他ピンではないため、どちらの状態でも切替可能**
- `LCDON`はNTSC/WEBモード中でもLCD (TFT) へ切り替わります。`SWITCH 1`/`SWITCH 3`でNTSC/WEBへ戻した場合もLCDON状態は維持されます

### TFT液晶 (ILI9341) の配線

| TFT端子 | GP | Pico 2 W物理ピン |
|---|---|---|
| SCK | GP14 | 19番 |
| MOSI (SDA) | GP15 | 20番 |
| CS | GP13 | 17番 |
| DC | GP16 | 21番 |
| RESET | GP12 | 16番 |
| VCC / LEDA | 3.3V | 3V3 (OUT) |
| GND | GND | GND |
| SDO (MISO) | 未接続可 | — (書き込み専用動作) |

※GP12-16はHDMI sockピンと共用のため、**LCDとHDMI sockを同時に接続して使用しないでください**
(排他制御により同時表示はできませんが、物理的に一方のみの接続を推奨)

---

## 4. SDカード — SDON / SDOFF

FAT32形式のSDカード (≤32GB推奨、SDXCはFAT32で再フォーマット) にプログラムを保存できます (スロット200-299)。

### 配線 (IchigoJamのI/Oポートと時分割共有 — IchigoJam-RP2040Zero/GivetakeJam_P準拠)

| SDモジュール端子 | GP | 共有するI/O |
|---|---|---|
| DAT3 / CS | GP6 | IN3 |
| DAT0 / MISO | GP8 | OUT1 |
| CLK / SCK | GP10 | OUT3 |
| CMD / MOSI | GP11 | OUT4 |
| CD (カード検出、LOW=挿入) | GP7 | IN4 (CD端子がない場合はGP7をGNDに直結=常時挿入扱い) |

- **SDON中は共有ピン (IN3/IN4/OUT1/OUT3/OUT4) のI/O命令がブロック**されます (`IN`/`OUT`/`PWM`/`WS.LED`/`IR.IN`)
- `SDOFF`でSDを解放すると、ピンはI/O状態に戻ります
- ポーリング方式のためSD読み書き中もDVI/NTSC/TFT/WEBの表示は維持されます (TFTはSDとSPI1を時分割共有、SD転送実行中の瞬間のみ更新が止まります)

### コマンド

| コマンド | 説明 |
|---|---|
| `SDON` | カード初期化+FAT32マウント → `SD ready (FAT32, 1000kHz)` |
| `SDOFF` | SD解放 (I/Oピンを復帰) |
| `SAVE 200` | P200.IJB (バイナリ、BASIC内部形式) |
| `SAVE 200,1` | **P200.BAS (アスキー形式・UTF-8)** — PCのエディタでそのまま閲覧・編集可 |
| `LOAD 200` / `LRUN 200` | .IJB優先、なければ.BASを自動判読 (LOADは現在のプログラムを消さずに読める) |
| `FILES` | SDON中はSDカード一覧 (200-299。番号/範囲明示指定は従来どおり) |

- `.BAS`は**UTF-8**で保存 (半角カナ1文字=3バイト。かな中心の長いプログラムは4096バイト制限に注意。**漢字は非対応、かなで記述**)
- LOADはUTF-8 (半角カナ/全角カナ→半角カナ、全角英数→半角の自動変換、BOM対応) と旧形式の生バイトを自動判別
- 読み取りCRC検査・書き込み後の全バイト照合を行います。失敗時は`SD read/write error`の詳細を表示
- ルートディレクトリのみ対応 (サブフォルダ不可、8.3形式ファイル名)

---

## 5. EJコマンドリファレンス

**標準形式**: `EJ CMD [ARG]` — no15dと同じく引用符なしで、コマンド名と引数を空白で区切ります。引数は行末まで読み、大文字・小文字・空白・コロン・記号を保持します。既存の `EJ "CMD"[,"ARG"]` / `EJ CMD,ARG` 形式も互換のため使用できます。

### WiFi / 時刻
| コマンド | 説明 |
|---|---|
| `EJ SETSSID <ssid>` | SSID保存 (flash不揮発) |
| `EJ SETPWD <pass>` | パスワード保存 |
| `EJ SETTOKEN <token>` | ThingsBoardアクセストークン保存 |
| `EJ SETSSIDHEX/SETPWDHEX/SETTOKENHEX <hex>` | 16進入力 (小文字・記号混在を正確に入力: 2桁×Nバイト) |
| `EJ APC` | 接続開始 (最大15秒待機、link状態を表示。**AP動作中は実行不可**) |
| `EJ APD` | 切断 (**AP動作中はAP停止→家のWiFiへ自動再接続**) |
| `EJ APS` | 接続状態表示 (1/0) |
| `EJ SETAPSSID <ssid>` | **Web表示モード (SWITCH 3) のAP SSID保存** (未設定時は既定 `Milkjam-xxxx`) |
| `EJ SETAPPASS <pass>` | **Web表示モードのAPパスワード保存** (8〜64文字、未設定時は `12345678`) |
| `EJ GETAPSSID` / `EJ GETAPPASS` | **Web表示モードのAP設定値表示** |
| `EJ RECONNECT` / `EJ RECONNECT <min>` | 自動再接続間隔 (0=OFF、分) |
| `EJ SYNCTIME` | NTP時刻同期 + **RTCへ自動書込** → `Synced:<日時>` |
| `EJ GETTIME` | RTCからJST時刻 `YYYY-MM-DDTHH:MM:SS` |
| `EJ SETTIME 2026-10-14T12:00:00` | JST指定でRTCへ書込 |
| `EJ GETIP` / `GETSSID` / `GETPWD` / `GETTOKEN` | 設定値表示 |

### センサー値取得 (GET系)
| コマンド | 表示 | 代入値 (×10系) |
|---|---|---|
| `EJ GETTEMP` | `23.5` | 235 (0.1℃単位) |
| `EJ GETEXTTEMP1` / `GETEXTTEMP2` | `22.1` 等 | ×10 (DS18B20 1本目/2本目、`EJ DS18B20 1` での有効化が必要、無効時は0) |
| `EJ GETHUM` | `45.2` | ×10 (0.1%RH) |
| `EJ GETPRESS` | `1013.25` | ×10 (**0.1hPa単位**=10132) |
| `EJ GETLUX` | `120` | lux整数値 (BH1750) |
| `EJ GETLTRLUX` | `45.3` | ×10 (LTR390照度2) |
| `EJ GETLTRUV` | UV指数相当 | ×10 |
| `EJ GETLTRUVCPS` | `123` | cps値 (LTR390 UVカウント) |
| `EJ GETDISTANCE` | `45.6` | ×10 (0.1cm、無効=0) |

- `GETxxx2` 形は×100の数値 (例: `GETTEMP2` → 2350)。関数形式 `?EJ("GETTEMP2")` も可 (引用符なし `?EJ(GETTEMP2)` 動作)
- **センサー値は1秒周期のバックグラウンド読み取り値**。BASICプログラムRUN中も更新される (`PAD.IN`・`GETALL`・TB送信ペイロードと同一の値)
- **SET*値キャッシュ**: `EJ SETTEMP 25` 等で値を固定 (`TEMP Set:25`)、`EJ SETCLEAR` で解除、`EJ SETALL` で現在値を一括キャッシュ。**SET*実行後はGET*が固定値になる** (OLED表示は生値のままなので変化し続ける点に注意、トラブル時は `EJ SETCLEAR` で解除)
- **オフセット較正**: `EJ OFFSETTEMP 1.5` 等5種 (flash不揮発、`TmpOfs:1.5`)、`EJ GETOFFSET` 表示、`EJ OFFSETCLEAR` 全消去、`EJ CALIBEXTTEMP` で外気温1を基準に本体温度と外気温2を自動較正

### ThingsBoard
| コマンド | 説明 |
|---|---|
| `EJ SENDTB` | 即時送信 → `TB Code:200` (SET*キャッシュ優先、送信後キャッシュクリア) |
| `EJ SENDTB <sec>` | 自動送信間隔設定 (flash不揮発、`0`=OFF) |
| `EJ GETQUEUE` | `Queue:n/8 (RAM)` オフラインキュー状況 |
| `EJ FLUSHQUEUE` | キュー全送信 → `Flushed:n` |
| `EJ CLEARQUEUE` | キュー全消去 |
| `EJ QUEUESTORE` / `EJ QUEUESTORE RAM` | 保存先表示/RAM選択 (LittleFS指定時は `LittleFS not available`) |

WiFi未接続時の`SENDTB`は取得時刻付きJSONをキューへ (`Queued(n)`)。最大8件、満杯時は最古を破棄。

### OLED制御
| コマンド | 説明 |
|---|---|
| `EJ OLEDFONT 0`〜`4` / `EJ OLEDFONT 8x13` | フォント切替 5x7 / 6x12 / **8x13 (標準)** / 9x15 / 10x20 (番号・名前で指定、flash保存) |
| `EJ GETFONT` | 現在のフォント表示 |
| `EJ OLEDPAGE 1`〜`5` / `EJ NEXTSCR` | 画面切替 |
| `EJ OLEDON` / `EJ OLEDOFF` | 直接描画モード (5画面表示を停止/再開) |
| `EJ OLEDCUR x,y` / `EJ OLEDCLEAR` / `EJ OLEDPRINT Hello world` | 直接描画モード中の描画 (baseline座標系、空白入り文字列可) |

### その他
| コマンド | 説明 |
|---|---|
| `EJ DS18B20 1` / `0` | DS18B20センサーの有効/無効切替 (既定OFF)。GP27をDS18B20用 (OneWire) / IN1用に切替、flash保存。実行中は表示が一瞬乱れるが自動修復される |
| `EJ DS18B20` | 状態表示 (rst=バス応答の有無、rom=ReadROMのCRC結果、n=検出数、検出ROMアドレス。CRC不一致ROMは`?`付き=クローン品の可能性) |
| `EJ GETALL` | 全センサー値JSON一括 |
| `EJ GETCONF` | 総合状態 (VER/SSID/TOKEN/IP/RTC/キュー/Auto/Recon/Font/Reset/オフセット) |
| `EJ GETRESET` | リセット原因 (`POR`=電源投入 / `WDT`=ウォッチドッグ) |
| `EJ CLS` | `Cleared` を返す (no15dの履歴クリア互換) |
| `EJ HELP` | 全コマンド一覧 |
| `EJ VER` | バージョン |

---

## 6. PAD.IN — センサー値の一括取得

```
PAD.IN [n]
```
全センサー値とRTC時刻を**16値の配列へ一括格納**します (IchigoJam標準の`ENV.IN`と同じ形式。値は1秒周期の定期読み取り値)。

| 配列 | 内容 | 単位 |
|---|---|---|
| [n+0] | 温度 (BME280) | 0.1℃ |
| [n+1] | 湿度 (BME280) | 0.1%RH |
| [n+2] | 気圧 (BME280) | 0.1hPa |
| [n+3] | 外気温1 (DS18B20) | 0.1℃ |
| [n+4] | 外気温2 (DS18B20) | 0.1℃ |
| [n+5] | 照度 (BH1750) | lux |
| [n+6] | 照度2 (LTR390) | 0.1lux |
| [n+7] | UVカウント (LTR390) | cps |
| [n+8] | 距離 (VL53L0X) | 0.1cm (無効=0) |
| [n+9] | 状態フラグ | bit0:BME280 bit1:BH1750 bit2:LTR390 bit3:VL53L0X bit4:DS18B20 bit5:RTC (1=認識済) |
| [n+10]〜[n+15] | 年 / 月 / 日 / 時 / 分 / 秒 | JST (RTCなし=0) |

配列番号に変数・式も使えます: `PAD.IN [100+N]`。範囲は [n+15] ≤ [357]。

## 7. EJ代入形式

`EJ`の後ろに**変数や配列を書くと、数値結果を代入して画面出力なし**になります (引用符不要):

```
EJ GETTEMP,A      → Aに温度×10を代入 (23.5℃なら A=235)
EJ GETTEMP,[100]  → [100]に代入
EJ GETTIME,[200]  → [200]〜[205]に年/月/日/時/分/秒 (JST) を代入
EJ SYNCTIME,A    → A=1 (同期成功) / 0
?EJ(GETTEMP)     → 関数形式 (式の中で使用可)
```
- 代入対象は数値を返すコマンド (GET系/SYNCTIME/SENDTB等) で、**変数は1文字+行末**の形式です
- ターゲットを書かない場合は従来どおり応答を画面表示します
- スケールはPAD.INと同一 (0.1単位系)

## 8. OLED画面リファレンス

`EJ OLEDPAGE n` / `EJ NEXTSCR` で5画面を巡回します。

| 画面 | 内容 |
|---|---|
| 1 環境 | 日付 / `JST hh:mm (曜日)` / 温度+外気温 / 湿度+気圧 / 照度+UV |
| 2 実験 | 外気温1 / 外気温2 / 照度 / 照度2 / `CPS:n D:n.n` |
| 3 較正 | 5種のオフセット値 (`EJ OFFSET*`で変更、画面を見ながら較正) |
| 4 WiFi | 接続状態 / 自動送信間隔 / SSID / IP / キュー数 |
| 5 バージョン | バージョン / センサー認識状況 |

右上のWiFiアイコン: 接続済み=波型、未接続=×型。フォントは5種 (`EJ OLEDFONT 0〜4`、8x13標準)。

## 9. ThingsBoard連携ガイド

1. ThingsBoardでデバイスを作成し、**アクセストークン**をコピー
2. Milkjam側の設定:
```
EJ SETTOKEN <アクセストークン>
EJ SENDTB          → TB Code:200
```
3. 送信先: `http://15sat.jp:8080/api/v1/<トークン>/telemetry` (ichigojam_iotpad_no15e準拠)
4. ペイロード形式 (ThingsBoard時系列API。`ts`はNTP/RTCの正確なUNIXミリ秒):
```json
{"ts":1791800000000,"values":{"temperature":23.5,"exttemp1":22.1,"exttemp2":-3.2,
 "humidity":45.2,"pressure":1013.25,"lux":120,"lux2":45.3,"uv_cps":123,"distance":45.6}}
```
5. 自動送信: `EJ SENDTB 60` (60秒ごと、flash保存で再起動後も継続)
6. **オフラインキュー**: WiFi未接続時の送信は自動でキューに入り、接続後の送信時に`ts`付きでまとめて送信 (最大8件)

## 10. BASICプログラムサンプル

### センサーロガー (1分ごとThingsBoard送信)
```
10 EJ SENDTB 60
20 PAD.IN [100]
30 ? "T:";[100]/10;"C H:";[101]/10;"%"
40 WAIT 300
50 GOTO 20
```

### 時刻表示 (RTC、WiFiなしで動作)
```
10 EJ GETTIME,[200]
20 ? [200];"/";[201];"/";[202];" ";[203];":";[204]
30 WAIT 600
40 GOTO 10
```

### 温度がしきい値を超えたら通知
```
10 EJ GETTEMP,A
20 IF A>300 ? "HOT!":EJ SENDTB
30 WAIT 60
40 GOTO 10
```

## 11. WS2812 LED / NEO.* / PCA9685 / DISTANCE

### WS2812B LED (WS.LED — 公式IchigoJam仕様)
```
10 CLV:LET [0],40,0,0  ' 緑40 赤0 青0
20 WS.LED 1            ' OUT1 (GP8) 接続の1個目を点灯
```
`WS.LED n{,repeat}` は公式仕様で、出力は OUT1 (GP8) 固定、色データは配列[0]から
GRB 3要素/LED (最大119個)。repeatを指定するとn個分のパターンをテープ長分タイル状に繰り返し送信します。
PIO送信のため表示やUSBキーボードは乱れません。OUT1はSDのMISOと共有のため、SDON中はブロックされます。
他のポート (OUT2-6/LED/GP2/OUT9-11) やPico 2 W内蔵LED (CYW43) は `NEO.SETUP` で使用します。

### NeoPixel ストリップ (NEO.*)
```
10 NEO.SETUP 9,8       ' ポート9に8個
20 NEO.PIXEL 0,NEO.RGB(255,0,0)
30 NEO.STRIP 1,7,0,40,0
```
回転/シフトは `NEO.ROTATELEFT/RIGHT`、`NEO.SHIFTLEFT/RIGHT`。
NEOSCROLL.* で 8x8 ドットマトリクスのテキストスクロールが可能。`NEOSCROLL.TEXT.FONT 6` (IchigoJam 8x8フォント) と `NEOSCROLL.CHR x,y,code{,color}` (文字コード指定) に対応。
詳細は `docs/NEO_JA.md`。

### PCA9685 (サーボ/PWM)
```
10 PCA9685.SETUP #40
20 PCA9685.SETFREQ 50
30 PCA9685.PWM 0,307   ' CH0 を 90°へ
```
I2C バス (GP4=SDA/GP5=SCL) はセンサー・OLEDと共有。詳細は `docs/PCA9685_JA.md`。

### 超音波距離センサ (DISTANCE)
```
10 D=DISTANCE(5,1)     ' TRIG=OUT5、ECHO=IN1
20 IF D<0 ?"OUT OF RANGE" ELSE ?D;" cm"
```
ECHO は 5V 出力のため分圧抵抗 (1kΩ/2kΩ) で 3.3V に下げて下さい。

## 12. トラブルシューティング

| 症状 | 対処 |
|---|---|
| 起動しない / 画面が出ない | UF2を書き直す。NTSC受信機の入力切替確認。HDMIはTVが480pに対応しているか確認。`SWITCH`でモード切替。ハードフォルト時のみUARTへレジスタダンプを出力 |
| HDMIに何も表示されない | `SWITCH 0`を確認。TV側が640x480 (VGA) を認識しないことがあるため本機は720x480p60 (TV互換480p) 出力。DVI sockの配線 (GP12-19) を確認 |
| TFTに何も表示されない | `LCDON`を実行 (LCD無効中は`SWITCH 2`がブロックされる)。配線 (SCK=GP14/MOSI=GP15/CS=GP13/DC=GP16/RESET=GP12) と3.3V電源を確認。白画面のままの場合は`src/tft.h`の`TFT_SPI_BAUD`を15.75MHzに落とす |
| `HDMI disabled` / `LCD disabled` と表示される | HDMI/LCDピン排他が働いています。HDMIに戻すには`LCDOFF`、LCDを使うには`LCDON` |
| `SD init error` / `SD FS error` | カード挿入と配線 (CS=GP6/MISO=GP8/CLK=GP10/MOSI=GP11/検出=GP7) を確認。**FAT32必須** (SDXC/exFATは再フォーマット)。CD端子がないモジュールはGP7をGNDへ |
| SD保存が失敗する | `SD read/write error`の詳細表示を確認。品質の悪いカードは`SD FALLBACK`で100kHzに自動低下します。書込み後の照合に失敗するカードは使用を避ける |
| WiFi接続しない | SSID/パスワード再設定 (`GETSSID`/`GETPWD`で確認)。UARTの`link=-2`=SSID未発見、`link=-3`=パスワード誤り。2.4GHz帯のみ対応 |
| `Sync Failed` | NTPサーバへ到達できず。`APC`で再接続後`SYNCTIME`再実行。DNSはWiFiルータ側設定も確認 |
| 時刻が9時間ずれる | RTCは**UTC保存・JST表示**仕様。RTCが古い場合は`SYNCTIME`で更新、または`SETTIME`で手動設定 |
| `TB Code`が200以外 | トークン再確認 (`GETTOKEN`)。ThingsBoard側デバイスの有効確認。`401`=トークン不正 |
| OLEDに何も表示されない | 接続 (SDA=GP4/SCL=GP5) とアドレス0x3Cを確認。EJ OLEDONで直接描画を確認 |
| LEDが高速点滅 (約8Hz) | ハードフォルト。UART (`HF core=... pc=... cfsr=...`) のダンプを記録すると原因特定できる |
| `EJ xxx`が`Unknown:xxx` | コマンド名確認 (`EJ HELP`)。引用符なし入力時はカンマ区切りに注意 |
| キーボードが効かない | Type-Cポート直結のUSBキーボードを使用 (PC経由のUSBハブは不可の場合あり) |
| ブラウザに画面が出ない / 接続が止まる | `SWITCH 3`を確認 (ステータスの`up=`がリセットされたらデバイス再起動)。AP (Milkjam-xxxx) への接続と`http://192.168.4.1`を確認。`[再接続]`/`[再読み込み]`ボタンを試す。PC側はWiFi省電力を無効化 (`iw dev wlan0 set power_save off`) |
| DS18B20の値が出ない | `EJ DS18B20 1` (GP27をOneWireに切替、実行直後に有効、初回値は約1秒後)。4.7kΩプルアップを確認 |
| DS18B20の2本目が認識されない (n=1) / 片方が0℃付近の値 | クローン品の可能性 (サーチ応答/CRCが不正確)。応答が確認できた正常な方を優先して認識。`EJ DS18B20` でn=とROM (2本のアドレスが重複していないか) を確認 |

---

ライセンス・商標については [README_JA.md](README_JA.md) を参照してください。
