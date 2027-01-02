//TFT液晶 (ILI9341 / ST7789 2.8インチ320x240) ドライバ — Milkjam (Raspberry Pi Pico 2 W)
//パネル種別はSWITCH 2,<flip>,<type>で指定 (0=ILI9341、1=ST7789+INVON、2=ST7789+INVOFF、flash保存)。
//ST7789もILI9341と同一の320x240横レイアウトのため描画系は共通 (差分は初期化シーケンスのみ)
//接続ピン (GP12-16) はDVI (HDMI sock、GP12-19) と共用のため排他で使用する:
//  LCDON中はSWITCH 0 (HDMI) への切替を禁止、LCDOFF中はSWITCH 2 (TFT) への切替を禁止 (SWITCHは排他を保証)
//  SCK=GP14 (19番ピン)、MOSI=GP15 (20番ピン)、CS=GP13 (17番ピン)、DC=GP16 (21番ピン)、RESET=GP12 (16番ピン)
//  VCC=3.3V、LEDA=3.3V (抵抗経由で明るさ調整可)、GND=GND、SDO (MISO) は未接続 (書き込み専用)
//SPI1はSDカード (SDON〜SDOFF、共有ピンGP6/8/10/11) と時分割共有する:
//タイマー経由の通常描画はSDON中スキップし、SDON中はメインループのtft_update_mainlineが
//SD操作の合間 (CS解放済み) に描画する (SDカードはCS=HIGH中はSPIトラフィックを無視するため共存可)
//描画はvramとシャドウ (前回表示内容) の差分があるセルのみをSPIで書き込む (白/黒の2色、DVIと同じ表示)
#ifndef __TFT_H__
#define __TFT_H__
#include "all_includes.h"
#include "hardware/spi.h"

//接続ピン (DVI sockピンGP12-19の内の5本 — HDMIと排他で使用)
#define TFT_SPI spi1
#define TFT_PIN_SCK 14
#define TFT_PIN_MOSI 15
#define TFT_PIN_CS 13
#define TFT_PIN_DC 16
#define TFT_PIN_RESET 12
//SPIクロック: 31.5MHzを要求 (270MHzからは27MHzに分周される。ILI9341の規格値は10MHzだが大半のモジュールは動作する。
//表示が化ける・白画面のままの場合は15.75MHzに落とす)
#define TFT_SPI_BAUD 31500000
//#define TFT_SPI_BAUD 15750000

#define TFT_WIDTH 320
#define TFT_HEIGHT 240
#define TFT_COLS 32
#define TFT_ROWS 24
//文字領域 (256x192) の画面内オフセット (DVIのMARGINと同じ位置)
#define TFT_OFFS_X ((TFT_WIDTH - TFT_COLS * 8) / 2)
#define TFT_OFFS_Y ((TFT_HEIGHT - TFT_ROWS * 8) / 2)

static bool tft_initialized = false;//GPIO・ILI9341の初期化済み
static volatile bool tft_stopped = true;//video_off中
static bool tft_force_redraw = false;//次回更新時に全セル再描画する
static uint8_t tft_shadow_vram[TFT_COLS * TFT_ROWS];//最後に表示したVRAMのコピー
static int16_t tft_shadow_cx = -1, tft_shadow_cy = -1;//最後に表示したカーソル位置
static uint8_t tft_shadow_invert = 0;
static uint8_t tft_shadow_mag = 0;
static bool tft_flip = false;//SWITCH 2,1: 画面を180°回転 (MADCTL 0xE8=MV|MX|MY)
static bool tft_madctl_pending = false;//tft_set_flipで設定、tft_update内でMADCTL書換+全画面消去

//パネル種別 (SWITCH 2,<flip>,<type>で指定、flash config [189]に保存、起動時に復元):
//  0=ILI9341 (既定)、1=ST7789 (INVONあり)、2=ST7789 (INVONなし)
//※MISO (SDO) は未接続のためコントローラのID自動判別は不可 — 表示が白黒反転する場合は1⇔2で切替する
//※2.8インチ320x240のST7789はILI9341と同一の320x240横レイアウトのため、描画系 (ウィンドウ設定/
//  セル差分更新/SD共有/回転) は共通。差分は初期化シーケンスのみ (tft_hw_init_st7789)
#define TFT_PANEL_ILI9341 0
#define TFT_PANEL_ST7789_INVON 1
#define TFT_PANEL_ST7789_INVOFF 2
#define TFT_PANEL_MAX TFT_PANEL_ST7789_INVOFF
static uint8_t tft_panel_type = TFT_PANEL_ILI9341;
static bool tft_reinit_pending = false;//パネル種別変更後の再初期化要求 (tft_update/tft_startで消費)

static int tft_active() {
    return tft_initialized && !tft_stopped;
}

void tft_stop() {
    tft_stopped = true;
}

static void tft_cs(bool select) {
    gpio_put(TFT_PIN_CS, !select);
}

static void tft_write_cmd(uint8_t cmd) {
    gpio_put(TFT_PIN_DC, 0);
    spi_write_blocking(TFT_SPI, &cmd, 1);
}

static void tft_write_data(const uint8_t* data, int len) {
    gpio_put(TFT_PIN_DC, 1);
    spi_write_blocking(TFT_SPI, data, len);
}

//コマンド+データを1トランザクション (CS確立) で書き込む
static void tft_write_reg(uint8_t cmd, const uint8_t* data, int len) {
    tft_cs(true);
    tft_write_cmd(cmd);
    if (len > 0) {
        tft_write_data(data, len);
    }
    tft_cs(false);
}

//書き込みウィンドウ設定 (CSはデータ書き込みが終わるまで維持する、呼び出し側でtft_cs(false)する)
static void tft_set_window(int x0, int y0, int x1, int y1) {
    uint8_t d[4];
    d[0] = x0 >> 8; d[1] = x0; d[2] = x1 >> 8; d[3] = x1;
    tft_write_cmd(0x2A);//CASET
    tft_write_data(d, 4);
    d[0] = y0 >> 8; d[1] = y0; d[2] = y1 >> 8; d[3] = y1;
    tft_write_cmd(0x2B);//PASET
    tft_write_data(d, 4);
    tft_write_cmd(0x2C);//RAMWR
}

//全画面黒クリア (320x240x16bpp、27MHzで約45ms)
static void tft_fill_black() {
    static uint8_t zeros[512];//0初期化 (RGB565の黒=0x0000)
    tft_cs(true);
    tft_set_window(0, 0, TFT_WIDTH - 1, TFT_HEIGHT - 1);
    for (int i = 0; i < TFT_WIDTH * TFT_HEIGHT * 2 / (int)sizeof(zeros); i++) {
        tft_write_data(zeros, sizeof(zeros));
    }
    tft_cs(false);
}

//SPI1をTFT用に設定する (SD側のspi_deinitやクロック切替に追従できるよう毎フレーム呼ぶ)
static void tft_spi_init() {
    spi_init(TFT_SPI, TFT_SPI_BAUD);
    spi_set_format(TFT_SPI, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    gpio_set_function(TFT_PIN_SCK, GPIO_FUNC_SPI);
    gpio_set_function(TFT_PIN_MOSI, GPIO_FUNC_SPI);
}

//ST7789 (320x240、2.8インチ) の初期化シーケンス
//(phyllosoma rp2350_lcd_2.c のST7789実績シーケンス準拠。白黒2色のためガンマ/色順序は表示に影響しない)
static void tft_hw_init_st7789() {
    gpio_put(TFT_PIN_CS, 1);
    //ハードウェアリセット
    gpio_put(TFT_PIN_RESET, 1);
    sleep_ms(100);
    gpio_put(TFT_PIN_RESET, 0);
    sleep_ms(100);
    gpio_put(TFT_PIN_RESET, 1);
    sleep_ms(100);
    tft_write_reg(0x11, NULL, 0);//SLPOUT
    sleep_ms(120);
    static const uint8_t colmod[] = {0x55};//16bpp
    tft_write_reg(0x3A, colmod, 1);
    static const uint8_t lcmctrl[] = {0x00};
    tft_write_reg(0xC0, lcmctrl, 1);
    static const uint8_t gmctrp[] = {0xD0, 0x08, 0x0F, 0x06, 0x06, 0x33, 0x30, 0x33, 0x47, 0x17, 0x13, 0x13, 0x2B, 0x31};
    tft_write_reg(0xE0, gmctrp, 14);
    static const uint8_t gmctrn[] = {0xD0, 0x0A, 0x11, 0x0B, 0x09, 0x07, 0x2F, 0x33, 0x47, 0x38, 0x15, 0x16, 0x2C, 0x32};
    tft_write_reg(0xE1, gmctrn, 14);
    sleep_ms(120);
    uint8_t madctl = tft_flip ? 0xE8 : 0x28;//横長 (MV|BGR、180°回転時はMV|MX|MY。白黒2色なので色順序は影響しない)
    tft_write_reg(0x36, &madctl, 1);
    if (tft_panel_type == TFT_PANEL_ST7789_INVON) {
        tft_write_reg(0x21, NULL, 0);//INVON (IPSパネル向け、白黒が反転する場合はINVOFFのtype 2を使う)
    } else {
        tft_write_reg(0x20, NULL, 0);//INVOFF
    }
    tft_write_reg(0x29, NULL, 0);//DISPON
    sleep_ms(50);
    tft_fill_black();
}

//パネル種別に応じた初期化の分岐
static void tft_hw_init() {
    if (tft_panel_type != TFT_PANEL_ILI9341) {
        tft_hw_init_st7789();
        return;
    }
    //ILI9341の初期化シーケンス (Adafruit ILI9341準拠の標準的な設定)
    gpio_put(TFT_PIN_CS, 1);
    //ハードウェアリセット
    gpio_put(TFT_PIN_RESET, 1);
    sleep_ms(50);
    gpio_put(TFT_PIN_RESET, 0);
    sleep_ms(20);
    gpio_put(TFT_PIN_RESET, 1);
    sleep_ms(150);

    tft_write_reg(0x01, NULL, 0);//SWRESET
    sleep_ms(150);
    static const uint8_t pwctrla[] = {0x00, 0xC1, 0x30};
    tft_write_reg(0xCF, pwctrla, 3);
    static const uint8_t prctrl[] = {0x64, 0x03, 0x12, 0x81};
    tft_write_reg(0xED, prctrl, 4);
    static const uint8_t dtctrl[] = {0x85, 0x00, 0x78};
    tft_write_reg(0xE8, dtctrl, 3);
    static const uint8_t pwctrlb[] = {0x39, 0x2C, 0x00, 0x34, 0x02};
    tft_write_reg(0xCB, pwctrlb, 5);
    static const uint8_t pwctrl1[] = {0x23};
    tft_write_reg(0xC0, pwctrl1, 1);
    static const uint8_t pwctrl2[] = {0x10};
    tft_write_reg(0xC1, pwctrl2, 1);
    static const uint8_t vmctrl1[] = {0x3E, 0x28};
    tft_write_reg(0xC5, vmctrl1, 2);
    static const uint8_t vmctrl2[] = {0x86};
    tft_write_reg(0xC7, vmctrl2, 1);
    static const uint8_t frmctr1[] = {0x00, 0x18};
    tft_write_reg(0xB1, frmctr1, 2);
    static const uint8_t enable3g[] = {0x00};
    tft_write_reg(0xF2, enable3g, 1);//3Gガンマ無効
    static const uint8_t gammaset[] = {0x01};
    tft_write_reg(0x26, gammaset, 1);
    uint8_t madctl = tft_flip ? 0xE8 : 0x28;//横長 (MV|BGR、180°回転時はMV|MX|MY。白黒2色なので色順序は影響しない)
    tft_write_reg(0x36, &madctl, 1);
    static const uint8_t colmod[] = {0x55};//16bpp
    tft_write_reg(0x3A, colmod, 1);
    static const uint8_t gmctrp[] = {0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08, 0x4E, 0xF1, 0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00};
    tft_write_reg(0xE0, gmctrp, 15);
    static const uint8_t gmctrn[] = {0x00, 0x0E, 0x14, 0x03, 0x11, 0x07, 0x31, 0xC1, 0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F};
    tft_write_reg(0xE1, gmctrn, 15);
    tft_write_reg(0x11, NULL, 0);//SLPOUT
    sleep_ms(120);
    tft_write_reg(0x29, NULL, 0);//DISPON
    sleep_ms(50);
    tft_fill_black();
}

//1セル (文字1文字分、8xmag x 8xmagピクセル) を描画する
//PCG (POKE #700-#7FF)・VIDEO反転・カーソルXORの描画ロジックはDVIのvram_to_framebuf_scanlineと同一
static void tft_push_cell(int x, int y, int ccx, int ccy) {
    uint8_t c = vram[y * SCREEN_W + x];
    int mag = 1 << _g.screen_big;
    int px = TFT_OFFS_X + x * 8 * mag;
    int py = TFT_OFFS_Y + y * 8 * mag;
    bool cursor_here = x == ccx && y == ccy;
    uint8_t cursor_mask = key_flg.insert ? 0xff : 0xf0;//挿入モードは文字全体、上書きモードは左半分を反転
    static uint8_t line[8 * 8 * 2];//1走査線分のRGB565バイト列 (mag最大8で128バイト)
    tft_cs(true);
    tft_set_window(px, py, px + 8 * mag - 1, py + 8 * mag - 1);
    for (int r = 0; r < 8; r++) {//フォントの8行
        uint8_t bits = CHAR_PATTERN[c * 8 + r];
        if (c >= 0xE0) {
            bits = screen_pcg[(c - 0xE0) * 8 + r];//POKEで書き換えられた文字はscreen_pcgを参照する
        }
        bits ^= 0xff * _g.screen_invert;//VIDEOコマンドでの画面の反転
        if (cursor_here) {
            bits ^= cursor_mask;//カーソル位置の文字をマスクXOR
        }
        int len = 0;
        for (int b = 0; b < 8; b++) {//1フォント行をmag倍に引き伸ばしたRGB565列を構築
            uint8_t byte = (bits & (0x80 >> b)) ? 0xFF : 0x00;//白=0xFFFF、黒=0x0000
            for (int k = 0; k < mag; k++) {
                line[len++] = byte;
                line[len++] = byte;
            }
        }
        for (int v = 0; v < mag; v++) {//1フォント行をmag走査線に引き伸ばす
            tft_write_data(line, len);
        }
    }
    tft_cs(false);
}

//vramとシャドウの差分があるセルのみILI9341へ書き込む
//sd_coexist=false: 60Hzタイマーから呼ぶ通常経路。SDがSPI1使用中 (SDON中) は何もしない
//sd_coexist=true:  メインラインからSDON中に呼ぶ描画経路。SPI1をSD⇔TFTで時分割共有する:
//  SD操作と操作の間は必ずCS (GP6) HIGH解放済みのため、SDカードはTFT向けのSPIトラフィックを無視する。
//  SD処理 (BASICコマンド実行) と本描画 (メインループ) は同一スレッドなので交差せず、
//  タイマー側のtft_updateはSDON中スキップするためSPI1が同時に触られることもない。
//  描画後にSPI1のbaudをSD側 (sd_read_hz) へ戻して次のSD転送に備える
static void tft_update_impl(bool visible_cursor, bool sd_coexist) {
    if (!tft_active() || !vram) {
        return;
    }
    if (tft_reinit_pending) {
        //パネル種別変更の反映: 新しいパネルで再初期化して全セル再描画する。
        //SWITCHコマンドの実行 (メインスレッド) と本関数 (60Hzタイマー割り込み内) が
        //SPI1を同時に触らないよう、再初期化はこのタイマー側で行う (tft_madctl_pendingと同一パターン)。
        //TFTモード外で種別が変更された場合はtft_start側で消費する
        tft_reinit_pending = false;
        tft_hw_init();
        tft_force_redraw = true;
        return;
    }
    bool blink = ((frames >> 4) & 1) != 0;
    int ccx = -1, ccy = -1;
    if (blink && visible_cursor && _g.cursory >= 0 && _g.cursorx >= 0 && _g.cursorx < SCREEN_W && _g.cursory < SCREEN_H) {
        ccx = _g.cursorx;
        ccy = _g.cursory;
    }
    int ncells = SCREEN_W * SCREEN_H;
    //まず差分があるか確認する (変化がなければSPIバスに触れない)
    bool any = tft_force_redraw || tft_madctl_pending || tft_shadow_invert != _g.screen_invert || tft_shadow_mag != _g.screen_big;
    if (!any) {
        for (int i = 0; i < ncells; i++) {
            if (tft_shadow_vram[i] != vram[i]) {
                any = true;
                break;
            }
        }
    }
    if (!any && ccx == tft_shadow_cx && ccy == tft_shadow_cy) {
        return;
    }
    if (sd_pins_reserved && !sd_coexist) {
        return;//SDカードがSPI1を使用中 → このフレームは更新しない (メインラインのtft_update_mainlineが代わりに描画する)
    }
    tft_spi_init();
    if (tft_madctl_pending) {
        //180°回転の反映: MADCTL書換後に全画面を消去する (座標系が反転するため、旧座標系に書かれた
        //GRAMは差分更新では消せない。消去後はforce_redrawで現在のvramを全再描画)
        uint8_t madctl = tft_flip ? 0xE8 : 0x28;
        tft_write_reg(0x36, &madctl, 1);
        tft_fill_black();
        tft_madctl_pending = false;
        tft_force_redraw = true;
    }
    for (int y = 0; y < SCREEN_H; y++) {
        for (int x = 0; x < SCREEN_W; x++) {
            int i = y * SCREEN_W + x;
            if (tft_force_redraw || tft_shadow_vram[i] != vram[i] || (x == tft_shadow_cx && y == tft_shadow_cy) || (x == ccx && y == ccy)) {
                tft_push_cell(x, y, ccx, ccy);
            }
        }
    }
    memcpy(tft_shadow_vram, vram, ncells);
    tft_shadow_cx = ccx;
    tft_shadow_cy = ccy;
    tft_shadow_invert = _g.screen_invert;
    tft_shadow_mag = _g.screen_big;
    tft_force_redraw = false;
    if (sd_coexist) {
        spi_set_baudrate(TFT_SPI, sd_read_hz);//SD側のbaudに戻す (次のSD転送向け、CSはHIGHで解放済み)
    }
}
//60Hzタイマーから呼ばれる (SDON中はスキップ、描画はメインラインのtft_update_mainlineが担当)
static void tft_update(bool visible_cursor) {
    tft_update_impl(visible_cursor, false);
}
//メインループから呼ばれる (SDON中のTFT描画。SPI1をSD⇔TFTで時分割共有)
static void tft_update_mainline(bool visible_cursor) {
    tft_update_impl(visible_cursor, true);
}

//TFT表示を開始する (video_switch_mode・video_output_initから呼ばれる)
//SDON中 (SDがSPI1占有中) のときはSDを一旦オフにしてTFTを優先する (再度SDONでSDは使用可)
//SWITCH 2,1用: 画面の180°回転を設定する
//MADCTL (MX/MY) はILI9341の描画座標系ごと反転させるため、反転前に書かれたGRAMは
//新しい座標系の差分更新では上書きされず残留する。そのため反映はtft_update (60Hzタイマー割り込み内) で
//「MADCTL書換 → 全画面消去 → 全セル再描画」の順で行う。
//ここではフラグの設定のみ行い、メインラインからSPIを直接触らない (tft_updateとのSPIトランザクション競合の回避)
void tft_set_flip(bool flip) {
    tft_flip = flip;
    tft_madctl_pending = true;
}

void tft_start() {
    if (tft_reinit_pending) {
        //パネル種別変更後の最初のTFT開始: メインスレッド側で再初期化する
        //(TFTモード中の変更はtft_updateが消費するため通常ここには来ない)
        tft_initialized = false;
        tft_reinit_pending = false;
    }
    if (sd_pins_reserved) {
        sd_card_off();
    }
    if (!tft_initialized) {
        gpio_init(TFT_PIN_CS);
        gpio_set_dir(TFT_PIN_CS, GPIO_OUT);
        gpio_put(TFT_PIN_CS, 1);
        gpio_init(TFT_PIN_DC);
        gpio_set_dir(TFT_PIN_DC, GPIO_OUT);
        gpio_init(TFT_PIN_RESET);
        gpio_set_dir(TFT_PIN_RESET, GPIO_OUT);
        gpio_put(TFT_PIN_RESET, 1);
        tft_spi_init();
        tft_hw_init();
        tft_initialized = true;
        tft_madctl_pending = false;//hw_initで現在のtft_flipどおりのMADCTLと全画面消去が済んでいる
    }
    tft_stopped = false;
    tft_force_redraw = true;//起動・再開時はシャドウを信頼せず全セル再描画する
}

//video_offからの再開 (video_onから呼ばれる)
//ハードウェアはそのまま (SDセッションも維持)。SDON中の画面更新はメインラインのtft_update_mainlineが継続する
void tft_resume() {
    tft_stopped = false;
    tft_force_redraw = true;
}

#endif
