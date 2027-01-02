#ifndef __INIT_H__
#define __INIT_H__
#include "all_includes.h"

//Raspberry Pi Pico 2 W (RP2350A + CYW43 WiFi)
// TMDS bit clock 270 MHz (CEA-861 720x480p60、VREG 1.20V)
//720*240ピクセルの画面として扱う (HSTX: 4bppグレースケール、PicoDVIフォールバック: 2bpp)
#define FRAME_MAX_WIDTH 720
#define FRAME_MAX_HEIGHT 240
#if MILKJAM_USE_HSTX
//4bpp (16階調)。1ピクセル4bit、白=0xF、黒=0x0。1ライン=720*4/8=360バイト (90ワード)
#define FRAME_BPP 4
#define FRAME_BYTES_PER_LINE (FRAME_MAX_WIDTH / 2)
#else
//2bpp (4階調)。1ピクセル2bit、白=0b11、黒=0b00。1ライン=720*2/8=180バイト (45ワード)
#define FRAME_BPP 2
#define FRAME_BYTES_PER_LINE (FRAME_MAX_WIDTH * 2 / 8)
#endif
#ifdef PICO_RP2350
#define VREG_VSEL VREG_VOLTAGE_1_20 //RP2350: 1.20V
#else
#define VREG_VSEL VREG_VOLTAGE_1_15 //RP2040: 仕様上限の1.15V
#endif
#define SCANLINE_INIT 2

//IchigoJam
#define FONT_SIZE 8
//文字は256x192を横9/4に補正して576x192にする
//(720x480は4:3表示時に画素が横長でないため、9/4補正で640x480時と同じ縦横比になる)
#define TEXT_WIDTH (CHAR_MAX_COLS * FONT_SIZE)
#define TEXT_SCALED_WIDTH (TEXT_WIDTH * 9 / 4)
#define MARGIN_WIDTH ((FRAME_MAX_WIDTH - TEXT_SCALED_WIDTH) / 2)
#define MARGIN_HEIGHT ((FRAME_MAX_HEIGHT - CHAR_MAX_ROWS * FONT_SIZE) / 2)

//IchigoJam Pと同一のUART0ピン (GP0=TX、GP1=RX) ※keyboard.hのUART_ID (uart0) と対
#define UART_TX_PIN 0
#define UART_RX_PIN 1

#ifdef MILKJAM_BOOT_TRACE
//printfはIJB_PICO_NO_PRINTで無効化されるため、診断はUART0へ直接出力する。
static volatile uint32_t trace_main_loops = 0;
static volatile uint32_t trace_timer_ticks = 0;
static volatile uint32_t trace_usb_ticks = 0;
static volatile uint32_t trace_hook_ticks = 0;
static volatile uint32_t trace_copy_ticks = 0;

static void trace_putc(char c) {
    uart_putc_raw(UART_ID, c);
}
static void trace_puts(const char* s) {
    while (*s) trace_putc(*s++);
}
static void trace_u32(uint32_t v) {
    char digits[10];
    uint8_t n = 0;
    do {
        digits[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n) trace_putc(digits[--n]);
}
static void trace_kv(const char* label, uint32_t v) {
    trace_putc(' ');
    trace_puts(label);
    trace_putc('=');
    trace_u32(v);
}
static void trace_stage(const char* stage) {
    trace_puts("\r\nBT ");
    trace_puts(stage);
    trace_kv("t", (uint32_t)(time_us_64() / 1000));
    trace_puts(" ms\r\n");
}
#endif

//flash設定セクタ内のビデオ関連設定のオフセット
//([0]はKBD用、[1]はビデオモード、[2]-[186]はWiFi/IOTPAD設定 (ext_wifi.h) が使用中のため衝突しない末尾を使う)
#define CFG_TFT_FLIP_OFF 187//TFT液晶の180°回転設定 (SWITCH 2,1)
#define CFG_LCD_ENABLED_OFF 188//LCDON/LCDOFFの排他状態 (1=LCD使用中: HDMIへの切替を禁止)
#define CFG_TFT_PANEL_OFF 189//TFTパネル種別 (SWITCH 2,<flip>,<type>: 0=ILI9341、1=ST7789+INVON、2=ST7789+INVOFF)

//pico
//グレースケールフレームバッファ (HSTX: 4bpp白=0xF黒=0x0、PicoDVIフォールバック: 2bpp白=0b11黒=0b00)
static uint8_t framebuf[FRAME_BYTES_PER_LINE * FRAME_MAX_HEIGHT] __attribute__((aligned(4)));

#if MILKJAM_USE_HSTX
#include "hstx_dvi.h"//HSTXドライバ (4bpp)。hstx_core1_main等を定義する

//4ピクセル(4bit)を9ピクセル(36bit)へ横9/4拡大するための表
//各ピクセルは4bpp (白=0xF、黒=0x0)、幅は3,2,2,2ピクセル (各ニブルは0xFか0x0)
static const uint64_t expand9_4bpp[16] = {
    0x000000000ULL, 0x000000FFFULL, 0x0000FF000ULL, 0x0000FFFFFULL,
    0x00FF00000ULL, 0x00FF00FFFULL, 0x00FFFF000ULL, 0x00FFFFFFFULL,
    0xFF0000000ULL, 0xFF0000FFFULL, 0xFF00FF000ULL, 0xFF00FFFFFULL,
    0xFFFF00000ULL, 0xFFFF00FFFULL, 0xFFFFFF000ULL, 0xFFFFFFFFFULL
};
#else
//4ピクセル(4bit)を9ピクセル(18bit)へ横9/4拡大するための表
//各ピクセルは2bpp (白=0b11、黒=0b00)、幅は3,2,2,2ピクセル
static const uint32_t expand9_2bpp[16] = {
    0x00000, 0x0003f, 0x003c0, 0x003ff, 0x03c00, 0x03c3f, 0x03fc0, 0x03fff,
    0x3c000, 0x3c03f, 0x3c3c0, 0x3c3ff, 0x3fc00, 0x3fc3f, 0x3ffc0, 0x3ffff
};

void core1_main() {
    dvi_register_irqs_this_core(&dvi0, DMA_IRQ_0);
    dvi_start(&dvi0);
    while (true) {
        uint32_t* scanbuf;
        queue_remove_blocking_u32(&dvi0.q_colour_valid, &scanbuf);
        uint32_t* tmdsbuf;
        queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
        tmds_encode_2bpp(scanbuf, tmdsbuf, FRAME_MAX_WIDTH);
        queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
        queue_add_blocking_u32(&dvi0.q_colour_free, &scanbuf);
    }
}

//この関数の実行時間が長くなるとUSBキーボードを使う時、不具合が起こる
void core1_scanline_callback() {
    // Discard any scanline pointers passed back
    uint32_t* bufptr;
    while (queue_try_remove_u32(&dvi0.q_colour_free, &bufptr))
        ;
    // // Note first two scanlines are pushed before DVI start
    static uint scanline = SCANLINE_INIT;
    bufptr = (uint32_t*)&framebuf[FRAME_BYTES_PER_LINE * scanline];
    queue_add_blocking_u32(&dvi0.q_colour_valid, &bufptr);
    scanline = (scanline + 1) % FRAME_MAX_HEIGHT;
    _g.linecnt++;
}
#endif
#if !MILKJAM_USE_HSTX
//PicoDVIフォールバックビルド (RP2040) は自己修復の対象外 (HSTX固有の監視機能のため)
static inline void hstx_selfheal_tick() {}
#endif

//1scanline分vramの内容をframebufに反映する
//framebufには720*240ピクセルのグレースケール色情報が入っている (HSTX: 4bpp白=0xF/黒=0x0、フォールバック: 2bpp白=0b11/黒=0b00)
//vramには32*24の文字情報が入っている(mag=1の場合)
//_g.screen_bigは0~3の範囲
//text_lineをローカルにしているのは、60HzタイマーISR (vram_to_framebuf_all) と
//メインループのカーソル行即時再描画 (main.c) の両方から呼ばれるため
//(static共有だとISRの割込みで書き換えられた内容をメインループ側が参照してしまう)
void vram_to_framebuf_scanline(uint scanline, bool visible_cursor) {
    uint8_t text_line[TEXT_WIDTH / 8];//1走査線分の文字データ (1bpp、横9/4補正前)
    int vram_y = ((scanline - MARGIN_HEIGHT) / FONT_SIZE) >> _g.screen_big;
    int mag = 1 << _g.screen_big;//文字の大きさの倍率　最大8倍
    if (0 <= vram_y && vram_y < SCREEN_H) {//scanlineが画面の表示範囲なら処理、そうでなければ黒のままでいいので何もしない
        int font_y = ((scanline - MARGIN_HEIGHT) % (FONT_SIZE << _g.screen_big)) >> _g.screen_big;
        uint64_t acc = 0;
        int nbits = 0;
        uint8_t* dst = text_line;
        uint8* c = &vram[vram_y * SCREEN_W];
        for (int vram_x = 0; vram_x < SCREEN_W; vram_x++) {
            unsigned char char_line = CHAR_PATTERN[*c * FONT_SIZE + font_y];
            if (*c >= 0xE0) {
                char_line = screen_pcg[(*c - 0xE0) * FONT_SIZE + font_y];//POKEで書き換えができる文字はscreen_pcgを参照する
            }
            c++;
            char_line ^= 0xff * _g.screen_invert;//VIDEOコマンドでの画面の反転を反映する
            if ((frames >> 4) & visible_cursor && _g.cursorx == vram_x && _g.cursory == vram_y) {//カーソルの位置の文字だけ反転させる
                char_line ^= key_flg.insert ? 0xff : 0xf0;//上書きモードなら文字全体を反転、挿入モードなら文字の左半分を反転
            }
            for (int x = 0; x < FONT_SIZE; x++) {
                uint32_t pixel = (char_line >> (7 - x)) & 0x01;
                for (int k = 0; k < mag; k++) {//文字の拡大 (各ピクセルをmag個複製)
                    acc |= pixel << nbits;
                    if (++nbits == 8) {
                        *dst++ = (uint8_t)acc;
                        acc = 0;
                        nbits = 0;
                    }
                }
            }
        }
        //256ピクセル(1bpp)を576ピクセルへ横9/4拡大する
        //(4ピクセルを9ピクセルへ、幅3,2,2,2で拡大する)
        uint8_t* out = &framebuf[scanline * FRAME_BYTES_PER_LINE + MARGIN_WIDTH * FRAME_BPP / 8];
        acc = 0;
        nbits = 0;
        for (int i = 0; i < sizeof(text_line); i++) {
            uint8_t b = text_line[i];
            for (int half = 0; half < 2; half++) {
#if MILKJAM_USE_HSTX
                uint64_t pat = expand9_4bpp[(b >> (half * 4)) & 0x0f];
                acc |= pat << nbits;
                nbits += 36;
#else
                uint32_t pat = expand9_2bpp[(b >> (half * 4)) & 0x0f];
                acc |= pat << nbits;
                nbits += 18;
#endif
                while (nbits >= 8) {
                    *out++ = (uint8_t)acc;
                    acc >>= 8;
                    nbits -= 8;
                }
            }
        }
    }
}

//DVI表示の差分更新用シャドウ (前回描画時のVRAMコードとカーソル状態)。
//60Hzごとの全画面コピー (HDMIで約4ms/フレーム) がcore0を占有しキー入力をもたつかせるため、
//変化のあった行だけを再描画する (アイドル時は比較のみで約0.2ms)
static uint8_t framebuf_shadow[CHAR_MAX_COLS * CHAR_MAX_ROWS];
static uint8_t shadow_big = 0xFF;//前回のscreen_big (0xFF=未初期化→全体再描画)
static uint8_t shadow_invert = 0xFF;
static uint8_t shadow_insert = 0xFF;//前回の挿入モード (カーソル形状に影響)
static uint8_t shadow_cursor_phase = 0xFF;//前回のカーソル点滅位相
static uint8_t shadow_cursor_visible = 0xFF;
static int shadow_cursorx = -1, shadow_cursory = -1;

void vram_to_framebuf_all(bool visible_cursor) {
    int w = SCREEN_W, h = SCREEN_H;
    uint8_t phase = (frames >> 4) & 1;
    //表示モード (拡大/反転) の変化と定期 (約1秒ごと) で全体再描画する (取りこぼしの保険)
    bool full = (_g.screen_big != shadow_big) || (_g.screen_invert != shadow_invert)
             || ((frames & 63) == 0);
    if (full) {
        shadow_big = _g.screen_big;
        shadow_invert = _g.screen_invert;
    }
    int row_lines = FONT_SIZE << _g.screen_big;
    for (int r = 0; r < h; r++) {
        uint8_t* row = &vram[r * w];
        uint8_t* sh = &framebuf_shadow[r * CHAR_MAX_COLS];
        //カーソル行 (現在のカーソル位置と前回のカーソル位置の両方):
        //位相・位置・挿入モード・表示状態の変化でも再描画する (カーソル跡の消去を含む)
        bool cursor_row_affected = (visible_cursor && _g.cursory == r)
                                || (shadow_cursor_visible && shadow_cursory == r);
        bool cursor_state_changed = cursor_row_affected &&
            (phase != shadow_cursor_phase
             || (visible_cursor && _g.cursorx != shadow_cursorx)
             || (uint8_t)key_flg.insert != shadow_insert
             || visible_cursor != shadow_cursor_visible);
        if (!full && !cursor_state_changed && memcmp(row, sh, w) == 0) {
            //PCG (0xE0-0xFF) 使用行は毎フレーム再描画 (POKE #700でのフォント書き換えに追従)
            bool has_pcg = false;
            for (int i = 0; i < w; i++) {
                if (row[i] >= 0xE0) { has_pcg = true; break; }
            }
            if (!has_pcg) continue;
        }
        int top = MARGIN_HEIGHT + r * row_lines;
        for (int sl = top; sl < top + row_lines; sl++) {
            vram_to_framebuf_scanline(sl, visible_cursor);
        }
        memcpy(sh, row, w);
    }
    shadow_cursorx = _g.cursorx;
    shadow_cursory = _g.cursory;
    shadow_cursor_phase = phase;
    shadow_insert = key_flg.insert;
    shadow_cursor_visible = visible_cursor ? 1 : 0;
}

//NTSC用フォントRAM (IchigoJamのフォント+PCG+カーソル表示用の0xFF)
//診断用カナリアで前後を挟む (structで物理レイアウトを保証)
struct {
    volatile uint32_t canary1;
    uint8_t fontram[256 * 8];
    volatile uint32_t canary2;
} ntsc_fg;
#define ntsc_fontram ntsc_fg.fontram
static volatile uint32_t ntsc_diag_error = 0;//診断用: 検知したメモリ破壊 (1:Fontp 2:vram 4:videomode 8:フォントRAM境界 16:DMAバッファ境界 32:走査線カウンタ 64:拡大倍率)
static uint32_t ntsc_diag_frames = 0;//診断用: 破壊を検知した時のフレーム数

//NTSCの1走査線ごとに呼ばれる (_g.linecnt++: TICK()、WAIT -n用)
static void __attribute__((noinline)) __not_in_flash_func(ntsc_line_callback)(void) {
    _g.linecnt++;
}

//表示シャドウバッファ: 60Hzタイマーがここへ描画し、フィールド境界フック (DMA IRQ) が
//TVRAMへ一括memcpyで反映する。TVRAMを60Hzタイマーから非同期に書き換えると
//表示合成と更新の位相がずれて1行分のティアが出るため、フィールド境界でのみ更新する
//完成フレームを保持したまま、もう1枚へ次のフレームを構築する。
//単一バッファだと60HzタイマーとNTSCフィールドの位相が固定されたとき、
//フックが毎回「構築中」を検出して、数十秒間まったく画面更新されないことがある。
#define TVRAM_SHADOW_BYTES (WIDTH_XMAX * WIDTH_Y * 2 + 1)
#define TVRAM_SHADOW_STRIDE ((TVRAM_SHADOW_BYTES + 3) & ~3)
//各行を4バイトアライメントにそろえ、DMA IRQ内のワードコピーを可能にする
static uint8_t tvram_shadow[2][TVRAM_SHADOW_STRIDE] __attribute__((aligned(4)));
static volatile uint8_t tvram_shadow_write = 0;
static volatile uint8_t tvram_shadow_ready_index = 0;
static volatile uint8_t tvram_shadow_building = 0;
static volatile uint8_t tvram_shadow_ready = 0;

static void tvram_shadow_publish(void) {
    tvram_shadow_building = 0;
    __dmb();
    tvram_shadow_ready_index = tvram_shadow_write;
    tvram_shadow_ready = 1;
    tvram_shadow_write ^= 1;
}

//1フレーム分vramの内容を表示シャドウバッファへ反映する (TVRAMへの反映はフィールドフック)
//VIDEO 3, 4 (screen_big) のときは1文字をmagxmag文字に複製して拡大表示する
void vram_to_tvram_all(bool visible_cursor) {
    uint8_t* shadow = tvram_shadow[tvram_shadow_write];
    //PCG (0xE0-0xFF) をフォントRAMへ反映 (POKE #700-#7FF対応)
    memcpy(ntsc_fontram + 0xE0 * 8, screen_pcg, SIZE_PCG * 8);

    //カーソルは属性ビット (IJ_ATTR_CURSOR) で描画側に伝える
    //フォントスロット0xFFをカーソルに使うとPCG文字 (0xE0-0xFF) と衝突しゴースト文字が出るため、
    //TVRAMには本来の文字コードを書き、描画時にマスクXORする (DVIと同じ方式)
    ntsc_cursor_mask = key_flg.insert ? 0xff : 0xf0;
    int cursor_pos = -1;
    if (((frames >> 4) & 1) && visible_cursor && _g.cursory >= 0 && _g.cursorx < SCREEN_W && _g.cursory < SCREEN_H) {
        cursor_pos = _g.cursory * SCREEN_W + _g.cursorx;
    }

    // ===== カラーモード (VIDEO 9/10: IJ_COLOR / COLOR_TEXT) =====
    // セル属性 = 下位4bit前景 / 上位4bit背景。反転・カーソルは前景と背景を入れ替える。
    if (videomode == VMODE_IJCOLOR) {
        // 32x24 IchigoJam互換レイアウト + カラー属性
        ntsc_mag = 1;
        for (int y = 0; y < SCREEN_H; y++) {
            for (int x = 0; x < SCREEN_W; x++) {
                int idx = y * SCREEN_W + x;
                uint8 a = screen_attr[idx];
                if (_g.screen_invert || idx == cursor_pos)
                    a = (uint8)(((a & 0x0F) << 4) | ((a >> 4) & 0x0F));
                shadow[idx] = vram[idx];
                shadow[IJ_ATTROFFSET + idx] = a;
            }
        }
        return;
    }
    if (videomode == VMODE_WIDETEXT) {
        // 42x27グリッド。32x24のテキストを左上に配置し、残りは背景色0。
        ntsc_mag = 1;
        for (int y = 0; y < SCREEN_H; y++) {
            for (int x = 0; x < SCREEN_W; x++) {
                int idx = y * SCREEN_W + x;
                uint8 a = screen_attr[idx];
                if (_g.screen_invert || idx == cursor_pos)
                    a = (uint8)(((a & 0x0F) << 4) | ((a >> 4) & 0x0F));
                shadow[y * WIDTH_X + x] = vram[idx];
                shadow[ATTROFFSET + y * WIDTH_X + x] = a;
            }
        }
        return;
    }

    // ===== 単色 IJTEXT (VIDEO 1-4) =====
    uint8 attr = _g.screen_invert ? IJ_ATTR_INVERT : 0;
    int mag = 1 << _g.screen_big;
    ntsc_mag = mag;//NTSC描画側に拡大倍率を伝える (複製セルを拡大グリフの断片として描画する)
    for (int y = 0; y < SCREEN_H; y++) {
        for (int x = 0; x < SCREEN_W; x++) {
            uint8 c = vram[y * SCREEN_W + x];
            uint8 cellattr = attr | (y * SCREEN_W + x == cursor_pos ? IJ_ATTR_CURSOR : 0);
            uint8* tvram_dst = shadow + y * mag * IJ_WIDTH + x * mag;
            uint8* attr_dst = shadow + IJ_ATTROFFSET + y * mag * IJ_WIDTH + x * mag;
            for (int j = 0; j < mag; j++) {
                for (int k = 0; k < mag; k++) {
                    tvram_dst[j * IJ_WIDTH + k] = c;
                    attr_dst[j * IJ_WIDTH + k] = cellattr;
                }
            }
        }
    }
}

//表示更新 (DMA IRQのフィールド境界フックから1回/フィールドで呼ばれる)。
//常に最新の完成バッファをコピーする。タイマーが次のフレームを構築中でも、
//もう1枚の完成バッファは変更されないため、位相が固定されても更新をスキップしない。
static void __attribute__((noinline)) __not_in_flash_func(field_display_update)(void) {
#ifdef MILKJAM_BOOT_TRACE
    trace_hook_ticks++;
#endif
    if (tvram_shadow_ready) {
        //SAVE中はXIPが停止するため、libcのmemcpyを呼ばずRAM内でワードコピーする
        const uint32_t* s = (const uint32_t*)tvram_shadow[tvram_shadow_ready_index];
        uint32_t* d = (uint32_t*)TVRAM;
        for (uint32_t n = sizeof(TVRAM) / 4; n; n--) *d++ = *s++;
        uint8_t* db = (uint8_t*)d;
        const uint8_t* sb = (const uint8_t*)s;
        for (uint32_t n = sizeof(TVRAM) & 3; n; n--) *db++ = *sb++;
#ifdef MILKJAM_BOOT_TRACE
        trace_copy_ticks++;
#endif
    }
}

//NTSCビデオ出力を初期化し開始する (クロックはNTSC_CLOCK_KHZ設定済みのこと)
void ntsc_init() {
    ntsc_fg.canary1 = 0xC0DE6001;//診断用カナリア
    ntsc_fg.canary2 = 0xC0DE6002;
    //IchigoJamのフォントをフォントRAMへ先にコピーしておく (0xE0-0xFFは毎フレームscreen_pcgから反映される)
    memcpy(ntsc_fontram, CHAR_PATTERN, 256 * 8);
    Fontp = ntsc_fontram;
    rp2040_pwm_ntsc_init(NTSC_PIN);
    screen_reset_palette();//COLOR用16色パレットをNTSCドライバへ反映
    ntsc_set_line_callback(ntsc_line_callback);
    ntscv_set_field_hook(field_display_update);//TVRAM反映をフィールド境界へ同期 (ティア防止)
    //IJTEXTモードへ直接設定する (set_videomodeだとstop/start_compositeが走り同期が乱れるため)
    videomode = VMODE_IJTEXT;
    twidth = IJ_WIDTH;
    twidthy = IJ_ROWS;
    attroffset = IJ_ATTROFFSET;
    ntsc_mag = 1 << _g.screen_big;//VIDEOコマンドの拡大設定を引き継ぐ
    clearscreen();
}

//flashの設定セクタからビデオ設定を読み込む
//([0]はKBD用、[1]をビデオモード、[187]をTFTの180°回転、[188]をLCDON/LCDOFFの排他状態、[189]をTFTパネル種別に使用)
uint8_t get_video_mode_config() {
    const uint8_t* config = get_flash(get_config_offset());
    tft_flip = config[CFG_TFT_FLIP_OFF] != 0;
    //1だけをLCDONとし、初期/消去済みflash (0xFF) や不正値はLCDOFFとして扱う
    lcd_enabled = config[CFG_LCD_ENABLED_OFF] == 1;
    //パネル種別: 初期/消去済みflash (0xFF) や不正値はILI9341として扱う
    tft_panel_type = config[CFG_TFT_PANEL_OFF] <= TFT_PANEL_MAX ? config[CFG_TFT_PANEL_OFF] : TFT_PANEL_ILI9341;
    uint8_t mode = config[1];
    if (mode > VIDEO_MODE_WEB) {
        mode = VIDEO_MODE_DVI;
    }
    //排他状態と矛盾するモードで保存されていたら代替モードで起動する (flash直接書き換え等の防御)
    if (mode == VIDEO_MODE_DVI && lcd_enabled) {
        mode = VIDEO_MODE_NTSC;//LCDON中はHDMI (DVI) が使用不可のためNTSCで起動する
    } else if (mode == VIDEO_MODE_TFT && !lcd_enabled) {
        mode = VIDEO_MODE_DVI;//LCDOFF中はLCD (TFT) が使用不可のためHDMIで起動する
    }
    return mode;
}

//ビデオモードとTFT回転・LCD排他状態・パネル種別をflashの設定セクタへ保存する
void save_video_mode_config(uint8_t mode) {
    uint32_t offset = get_config_offset();
    memcpy(tflash, get_flash(offset), FLASH_SECTOR_SIZE);
    tflash[1] = mode;
    tflash[CFG_TFT_FLIP_OFF] = tft_flip;//TFTの180°回転設定も併せて保存
    tflash[CFG_LCD_ENABLED_OFF] = lcd_enabled;//LCDON/LCDOFFの排他状態も併せて保存
    tflash[CFG_TFT_PANEL_OFF] = tft_panel_type;//TFTパネル種別も併せて保存
    if (video_output_mode == VIDEO_MODE_DVI) {
        //DVIは書込中に映像を維持できないため、停止/再開する (停止状態だったら再開しない)
        bool active = video_active();
        video_off(0);
        int save = save_and_disable_interrupts();
        (void)flash_write_sector_safe(offset, tflash);
        //フラッシュ書込後はDMA完了割込みが再開しないことがあるため次回開始時にDMAブロックをリセットする
        hstx_block_reset_pending = true;
        if (active) {
            //割込み禁止中に再開する: DMAブロックのリセットを割込み許可後に行うと
            //稼働中のCYW43等のDMA転送を破壊しドライバのエラー復旧がcore0を消費して
            //キー入力がもたつくため。hstx_send_cmdは割込みを必要としない (SEV/WFE) ので安全
            video_on();
        }
        restore_interrupts(save);
    } else {
        if (video_clock_is_ntsc()) {
            bool active = video_active();
            video_off(0);
            (void)flash_write_sector_safe(offset, tflash);
            if (active) video_on();
        } else {
            //TFTは書込中も信号を維持し、タイマー駆動の画面更新だけが一時停止する
            int save = save_and_disable_interrupts();
            (void)flash_write_sector_safe(offset, tflash);
            restore_interrupts(save);
        }
    }
}

//DVI/core1が初期化済みか (NTSC/TFTモードで起動したときはSWITCH 0のときまで初期化されない)
static bool dvi_initialized = false;
#if !MILKJAM_USE_HSTX
void picodvi_init();//後ろで定義
#endif

//HDMI (DVI) バックエンドの初期化・開始・停止・状態取得
//HSTXビルドではsrc/hstx_dvi.hの実装、フォールバックビルドではPicoDVI (PIO) を使用する
void dvi_backend_init() {
#if MILKJAM_USE_HSTX
    hstx_dvi_prepare();
    dvi_initialized = true;
    dvi_backend_start();//core1 (起動済み) へSTARTコマンドを送り、処理完了まで待つ
#else
    picodvi_init();
#endif
}

void dvi_backend_start() {
#if MILKJAM_USE_HSTX
    hstx_dvi_start();
#else
    dvi_start(&dvi0);
#endif
}

void dvi_backend_stop() {
#if MILKJAM_USE_HSTX
    hstx_dvi_stop();
#else
    dvi_stop(&dvi0);
#endif
}

int dvi_backend_active() {
#if MILKJAM_USE_HSTX
    return hstx_dvi_active();
#else
    return dvi0.dvi_started;
#endif
}

//SWITCHコマンドでDVI(HDMI)/NTSC(コンポジット)/TFT(ILI9341)/WEB(NTSC+ブラウザ)を切り替える
//NTSC/WEBは専用クロック (157.5MHz)、DVI/TFTは同一クロック (270MHz) なのでTFT⇔DVIはクロック変更不要
//NTSC/WEBとの切替では両システムの停止/再開と、クロック依存の周辺 (UART/PWM/SPI) の再設定を行う
//WEBモードはNTSC出力をローカル表示として継続し、加えてWiFi AP+Webサーバーを起動する (ext_web.h)
void video_switch_mode(uint8_t mode) {
    bool active = video_active();
    //現在のモードを停止する (core1はDVIのキュー待ちでアイドルになる)
    int save = save_and_disable_interrupts();
    if (video_clock_is_ntsc()) {
        ntsc_release();
    } else if (video_output_mode == VIDEO_MODE_TFT) {
        tft_stop();
    } else {
        dvi_backend_stop();
    }
    if (mode == VIDEO_MODE_NTSC || mode == VIDEO_MODE_WEB) {
        //※ここではvideo_output_modeがまだ旧モードのため新モード(mode)で判定する
        set_sys_clock_khz(NTSC_CLOCK_KHZ, true);
    } else {
        set_sys_clock_khz(VIDEO_BIT_CLK_KHZ, true);
    }
    restore_interrupts(save);//割り込み禁止区間は最小にする (NTSCの走査線更新が遅れるため)
    //CYW43 (WiFi) のPIO SPI分周比を新しいクロックに合わせ直す (固定のままだと
    //SPI速度がクロックに比例して変動し、270MHzでは規格速度を超えてエラー復旧が
    //core0を圧迫してキー入力がもたつく)。※割込み許可後 (cyw43ロック取得して安全な
    //タイミング) に適用する: 割込み禁止中にCLKDIVを書き換えると動作中のSPI転送を壊す
    iotpad_cyw43_reapply_clock();
    set_uart_bps();
    io_reconfig_pwm();
    sd_reconfig_spi();//SD使用中ならSPI1のbaudを新しいクロックに合わせ直す
    i2c_reconfig();//I2C (OLED/センサー) もdividerが起動時のclk_sys基準のため再設定する
    video_output_mode = mode;
    sound_update_mode_gate();//ビデオモードに応じて音声 (PSG) の使用可否を更新
    if (video_clock_is_ntsc()) {
        ntsc_init();
    } else if (mode == VIDEO_MODE_TFT) {
        tft_start();
    } else {
        if (dvi_initialized) {
            dvi_backend_start();//core1の割込み待ちは生きているので即再開する
        } else {
            dvi_backend_init();//NTSC/TFTモードで起動したときはDVIもcore1も未初期化なのでここで初期化する
        }
    }
    save_video_mode_config(mode);
    //Web表示モード: AP+Webサーバーの開始/停止 (NTSC初期化後に行うためメッセージが画面に表示される)
    if (mode == VIDEO_MODE_WEB) {
        iotpad_web_ap_start();
    } else {
        iotpad_web_ap_stop();
    }
    if (!active) {
        video_off(0);//切替前に映像停止状態だったら停止を維持
    }
}

//SWITCHコマンドの実体 (basic.hのcommand_lcdから呼ばれる)
//SWITCH 0:DVI(HDMI)、SWITCH 1:NTSC(コンポジット)、SWITCH 2:TFT(ILI9341)、SWITCH 3:WEB(NTSC+ブラウザ)、SWITCH (引数なし): 次のモードへ
//flip: -1=変更なし (省略/F10トグル時。設定は維持される)、0:TFT通常向き、1:TFT180°回転 (0/1指定時はflashに保存)
//
//TFT液晶 (GP12-16) はDVI (HDMI sock、GP12-19) とピンを共用するため排他で使用する (安全担保):
//  LCDON中 (lcd_enabled=1) はSWITCH 0 (HDMI) をブロック、LCDOFF中 (lcd_enabled=0) はSWITCH 2 (LCD) をブロック
//  NTSC (GP3) は排他ピンではないため常に切替可能
//type: TFTパネル種別 (0=ILI9341、1=ST7789+INVON、2=ST7789+INVOFF、-1=変更なし)。
//  flash [189] に保存され起動時に復元。TFTモード中の変更はtft_update (タイマー側) が、
//  TFTモード外での変更は次のtft_startが再初期化を行う (tft_reinit_pending)
void IJB_lcd(uint mode, int flip, int type) {
    if (mode > VIDEO_MODE_WEB) {
        mode = VIDEO_MODE_DVI;
    }
    bool type_changed = false;
    if (type >= 0 && type != (int)tft_panel_type) {
        if (type > TFT_PANEL_MAX) {
            put_str("Type 0-2 (0=ILI9341 1/2=ST7789)\n");
            return;
        }
        tft_panel_type = (uint8_t)type;//パネル種別は不揮発設定のためモードガードの前に適用する
        tft_reinit_pending = true;//再初期化はtft_update (タイマー側) または次のtft_startで行う
        type_changed = true;
    }
    //HDMI/LCDピン排他のガード: 禁止されたモードへの切替はメッセージを表示して拒否する (プログラムは継続)
    if (mode == VIDEO_MODE_DVI && lcd_enabled) {
        put_str("HDMI disabled (LCDOFF to use)\n");
        return;
    }
    if (mode == VIDEO_MODE_TFT && !lcd_enabled) {
        put_str("LCD disabled (LCDON to use)\n");
        return;
    }
    if (flip >= 0 && tft_flip != (flip != 0)) {
        tft_set_flip(flip != 0);
        screen_clear();//180°回転でTFTの描画座標系が反転するため、画面を消去して残留を防ぐ
        if ((uint8)mode == video_output_mode) {
            save_video_mode_config(video_output_mode);//モード切替なしならここで保存 (切替時はvideo_switch_mode内で保存される)
        }
    } else if (type_changed && (uint8)mode == video_output_mode) {
        save_video_mode_config(video_output_mode);//モード切替なしならここで保存 (切替時はvideo_switch_mode内で保存される)
    }
    _g.display_mode = mode;
    if ((uint8)mode == video_output_mode) {
        if (mode == VIDEO_MODE_WEB) {
            if (!iotpad_wifi_started) { //非WiFiボード (pico/pico2): WiFiチップが無いためWEB表示は不可
                put_str("WEB unavailable (no WiFi)\n");
                return;
            }
            iotpad_web_ap_start(); //SWITCH 3再入力: 稼働中ならAP/URL情報を再表示
        }
        return;
    }
    if (mode == VIDEO_MODE_WEB && !iotpad_wifi_started) { //非WiFiボード: WEB表示は不可
        put_str("WEB unavailable (no WiFi)\n");
        return;
    }
    video_switch_mode(mode);//TFTモードへの切替時はtft_startで新しいMADCTL (180°設定) が反映される
}

//SWITCH (引数なし) で次に切り替えるモードを返す (DVI→NTSC→TFT→WEB→DVIの順)
//LCDON/LCDOFFの排他でブロックされているモードはスキップする (NTSC/WEBは常に使用可能)
//非WiFiボード (pico/pico2) ではWEBモードもスキップする
int video_next_mode() {
    uint8_t mode = _g.display_mode;
    for (int i = 0; i < 3; i++) {
        mode = mode >= VIDEO_MODE_WEB ? VIDEO_MODE_DVI : mode + 1;
        if (mode == VIDEO_MODE_DVI && lcd_enabled) {
            continue;//LCDON中はHDMI不可
        }
        if (mode == VIDEO_MODE_TFT && !lcd_enabled) {
            continue;//LCDOFF中はLCD不可
        }
        if (mode == VIDEO_MODE_WEB && !iotpad_wifi_started) {
            continue;//非WiFiボードはWEB不可
        }
        return mode;
    }
    return VIDEO_MODE_NTSC;//ブロックされるのは高々2モードのため通常3周目はない (防御)
}

//LCDON/LCDOFFコマンドの実体 (basic.hのディスパッチから呼ばれる)
//TFT液晶 (GP12-16) とHDMI sock (GP12-19) はピンを共用するため排他で使用する:
//  LCDON: LCDを有効化してLCD (TFT) モードへ切り替える。以後SWITCH 0 (HDMI) はブロックされる
//  LCDOFF: LCDを無効化し、LCDモード中ならHDMI (DVI) へ切り替わる。以後SWITCH 2 (LCD) はブロックされる
//  排他状態と表示モードはflashに保存され、再起動後も維持される (初期/未設定時はLCDOFF+DVI)
void IJB_lcdon() {
    token_end();
    if (_g.err) return;
    lcd_enabled = 1;
    if (video_output_mode != VIDEO_MODE_TFT) {
        IJB_lcd(VIDEO_MODE_TFT, -1, -1);//排他ガードはlcd_enabled=1の後なので通る。video_switch_mode内で設定が保存される
    } else {
        save_video_mode_config(video_output_mode);//同じ状態でもLCDONとTFTモードを確実にflashへ保存する
    }
}

void IJB_lcdoff() {
    token_end();
    if (_g.err) return;
    lcd_enabled = 0;
    if (video_output_mode == VIDEO_MODE_TFT) {
        IJB_lcd(VIDEO_MODE_DVI, -1, -1);//排他ガードはlcd_enabled=0の後なので通る。video_switch_mode内で設定が保存される
    } else {
        save_video_mode_config(video_output_mode);//同じ状態でもLCDOFFと現在のモードを確実にflashへ保存する
    }
}

//hid_app.cが複雑になってるので、もっと簡潔に処理できるなら直したい
void putc_long_press_key() {
    int save = save_and_disable_interrupts();//割り込みを止めないとなぜかtime-us-64() - lp.last_key_report_timeがオーバーフローする時がある
    int interval = lp.is_first_putc ? 500000 : 100000;//キーを長押しした時、最初の1回だけ入力の間隔を長くする
    if (time_us_64() - lp.last_key_report_time > interval) {
        lp.last_key_report_time = time_us_64();
        if (lp.last_char != 0) {
            key_pushc(lp.last_char);
            lp.is_first_putc = false;
        }
    }
    restore_interrupts(save);
}

//===== PICO2内蔵LED (CYW43 WL_GPIO0) のハートビート/診断表示 =====
//起動モードを点滅回数で伝える: HDMI/DVI/TFT=2回、NTSC=3回+3秒消灯
//通常は約1Hzのハートビート点滅、エラー検知時は常時点灯、NTSCメモリ破壊検知時は高速点滅
static bool heartbeat_wdt_reset;//直前のリセット原因がウォッチドッグ (core0固まりによる自動再起動)
static bool heartbeat_boot_active;//ブートシーケンス実行中 (timer()のハートビートを抑止)

//ハートビートLED用のエラー判定 (true=エラー、LED常時点灯)
static bool heartbeat_has_error() {
    if (ntsc_diag_error) return true;//NTSC診断エラー (メモリ破壊等)
    if (!video_active()) return true;//ビデオ出力が停止/未初期化
    if (!iotpad_wifi_started) return true;//CYW43 (WiFi) 初期化失敗
    if (heartbeat_wdt_reset) return true;//ウォッチドッグ再起動後 (前回core0が固まっていた)
    return false;
}

//ブート時ハートビートシーケンス (iotpad_wifi_bootinit()の後、cyw43_arch_init成功後に呼ぶ)
//HDMI/DVI/TFTで起動: 2回点滅 → ハートビートへ
//NTSCで起動: 3回点滅 → 正常ならハートビートへ、エラーなら常時点灯
//WEBで起動: 4回点滅 → ハートビートへ (AP起動はiotpad_wifi_bootinit内)
void heartbeat_boot_sequence() {
    heartbeat_wdt_reset = watchdog_caused_reboot();//リセット原因を記録
    heartbeat_boot_active = true;//シーケンス中はtimer()のハートビートを止める
    int blinks = video_output_mode == VIDEO_MODE_NTSC ? 3
               : video_output_mode == VIDEO_MODE_WEB ? 4 : 2;
    for (int i = 0; i < blinks; i++) {
        iotpad_wl_led_set(true);
        iotpad_wl_led_apply();//メインスレッドなので即時反映できる
        sleep_ms(200);
        iotpad_wl_led_set(false);
        iotpad_wl_led_apply();
        sleep_ms(200);
    }
    if (video_output_mode == VIDEO_MODE_NTSC) {
        if (heartbeat_has_error()) {
            iotpad_wl_led_set(true);//エラー: 常時点灯
            iotpad_wl_led_apply();
        }
    }
    heartbeat_boot_active = false;
}

bool timer(repeating_timer_t* rt) {
    uint32_t isr_t0 = time_us_32();
#ifdef MILKJAM_BOOT_TRACE
    trace_timer_ticks++;
#endif
    frames++;
    watchdog_update();//ウォッチドッグをfeedする (core0が固まったら自動再起動)
    psg_tick();
    set_tone();
    if (video_active()) {
        if (video_clock_is_ntsc()) {
            //NTSC整合性チェック (診断用): メモリ破壊を検知したらエラー番号を画面に表示し、以降の通常画面更新を止める
            //(WEBモードもNTSC出力をローカル表示として使うため同一経路。ブラウザへの転送はext_web.hがTVRAMの差分で行う)
            uint32_t err = 0;
            if (Fontp != ntsc_fontram) err |= 1;//フォントポインタ破壊
            if (vram != (uint8*)RAM_VRAM) err |= 2;//VRAMポインタ破壊
            if (videomode != VMODE_IJTEXT && videomode != VMODE_IJCOLOR &&
                videomode != VMODE_WIDETEXT && videomode != VMODE_MONOTEXT &&
                videomode != VMODE_WIDEGRPH) err |= 4;//ビデオモード破壊
            if (ntsc_fg.canary1 != 0xC0DE6001 || ntsc_fg.canary2 != 0xC0DE6002) err |= 8;//フォントRAM境界破壊
            if (ntscv_guard_a() != NTSCV_GUARD_A_VALUE || ntscv_guard_b() != NTSCV_GUARD_B_VALUE) err |= 16;//DMAバッファ境界破壊
            if (ntsc_scanline() >= NUM_LINES) err |= 32;//走査線カウンタ破壊
            if (ntsc_mag != 1 && ntsc_mag != 2 && ntsc_mag != 4 && ntsc_mag != 8) err |= 64;//拡大倍率破壊
            //瞬間的な遷移 (SAVE/KBDフラッシュ書込後の再初期化やCOLOR用のntsc_restart_modeで
            //約1ms以内に復帰する一時状態) の誤検知を防ぐため、
            //同一エラーが3フレーム連続 (50ms) 継続した場合のみラッチする
            static uint32_t diag_prev_err = 0;
            static uint8_t diag_persist = 0;
            if (err) {
                if (!ntsc_diag_error) {
                    if (err == diag_prev_err) {
                        if (++diag_persist >= 3) {
                            ntsc_diag_error = err;
                            ntsc_diag_frames = frames;
                        }
                    } else {
                        diag_prev_err = err;
                        diag_persist = 1;
                    }
                }
            } else {
                diag_persist = 0;//エラーが消えたら連続カウントをリセット
            }
            if (ntsc_diag_error) {
                //エラー表示をシャドウへ構築する (TVRAMへの反映はフィールドフックで行う)
                tvram_shadow_building = 1;
                uint8* shadow = tvram_shadow[tvram_shadow_write];
                clearscreen();
                memset(shadow, 0, sizeof tvram_shadow[0]);
                uint8* p = shadow;
                *p++ = 'E';
                *p++ = '0' + ntsc_diag_error / 10;
                *p++ = '0' + ntsc_diag_error % 10;
                *p++ = ' ';
                *p++ = 'F';
                uint32 f = ntsc_diag_frames % 1000;
                *p++ = '0' + f / 100;
                *p++ = '0' + (f / 10) % 10;
                *p++ = '0' + f % 10;
                //E番号が見えるよう、先頭8セルの属性を白(前景7/背景0)にする (カラーモード用)
                for (int i = 0; i < 8; i++) {
                    shadow[IJ_ATTROFFSET + i] = 0x07;
                    shadow[ATTROFFSET + i] = 0x07;
                }
                tvram_shadow_publish();
            } else {
                tvram_shadow_building = 1;
                vram_to_tvram_all(_g.cursorflg);
                tvram_shadow_publish();
            }
        } else if (video_output_mode == VIDEO_MODE_TFT) {
            //TFTは差分更新 (SDがSPI1使用中はスキップ)、走査線カウンタは1フレーム240ラインとする
            tft_update(_g.cursorflg);
            _g.linecnt += FRAME_MAX_HEIGHT;
        } else {
            vram_to_framebuf_all(_g.cursorflg);
#if MILKJAM_USE_HSTX
            //診断+自己修復: core1のDMA完了割込み (映像リング) が進行しているか確認する。
            //チェーンが停止すると映像だけ黒のままcore0 (キー入力等) は生き続けるため、
            //32フレームごとにIRQカウンタの進行を見て、停止検知をUART (GP0) へ出力しつつ
            //自己修復要求を立てる (実際の修復はメインループのhstx_selfheal_tickが行う)
            //※「一度でも割込みが進行した後に停止した」場合のみ修復する (起動直後の
            //  開始待ちを停止と誤検知して起動中のcore1を壊さないようにする)
            static uint32_t hstx_diag_last_irq = 0;
            static uint8_t hstx_diag_stall_logged = 0;
            static bool hstx_diag_seen_irq = false;
            if ((frames & 31) == 0) {
                uint32_t now = hstx_irq_count;
                if (now != hstx_diag_last_irq) {
                    hstx_diag_last_irq = now;
                    hstx_diag_stall_logged = 0;
                    hstx_diag_seen_irq = true;
                } else if (hstx_diag_seen_irq) {
                    hstx_heal_requested = true;
                    if (!hstx_diag_stall_logged) {
                        hstx_diag_stall_logged = 1;
                        iotpad_dbg_str("HSTX STALL\n");
                    }
                }
            }
#endif
        }
    }
    //診断: 表示更新を含む割込み処理時間の最大値を1秒ごとに公開 (OLEDに表示)。
    {
        uint32_t dur = time_us_32() - isr_t0;
        static uint32_t isr_max = 0;
        if (dur > isr_max) isr_max = dur;
        if ((frames % 60) == 0) {
            iotpad_diag_isr_us = isr_max;
            isr_max = 0;
        }
    }
    putc_long_press_key();
    //PICO2内蔵LED (CYW43経由) の診断表示: 通常は約1Hzで点滅、エラー検知時は常時点灯、
    //NTSCメモリ破壊検知時は高速点滅。点滅が止まっていたらcore0が固まっている (ウォッチドッグが8秒後に再起動)
    if (!heartbeat_boot_active) {//ブートシーケンス実行中はLEDに触れない
        if (ntsc_diag_error) {
            if ((frames & 7) == 0) iotpad_wl_led_toggle();
        } else if (heartbeat_has_error()) {
            iotpad_wl_led_set(true);//エラー: 常時点灯
        } else if ((frames & 31) == 0) {
            iotpad_wl_led_toggle();//ハートビート: 約1Hz
        }
    }
    return true;
}

//USBホスト処理専用タイマー (1ms): 60Hz表示タイマーからtuh_taskを分離する。
//キーボード接続時の列挙処理が表示割込みを長時間占有し、NTSCが黒画面になるのを防ぐ。
//tuh_taskは1つのコンテキストからのみ呼ぶ。正の周期を使い、処理が1msを超えても
//遅延分を詰めて連続実行しないようにする。
bool usb_timer(repeating_timer_t* rt) {
#ifdef MILKJAM_BOOT_TRACE
    trace_usb_ticks++;
    uint32_t usb_t0 = time_us_32();
#endif
    tuh_task();
#ifdef MILKJAM_BOOT_TRACE
    uint32_t usb_ms = (time_us_32() - usb_t0) / 1000;
    if (usb_ms >= 100) {
        trace_puts("\r\nBT usb");
        trace_kv("duration_ms", usb_ms);
        trace_puts("\r\n");
    }
#endif
    return true;
}

//ハードフォルト時にフォルト位置をUART(GP0 TX、115200)へ出力し、LEDを高速点滅させる (診断用)
//ウォッチドッグを止めないと8秒後に再起動して出力が消えてしまう
//※nakedのisr_hardfaultのインラインアセンブラから参照されるためstaticにしない
void hardfault_report(uint32_t* frame, uint32_t exc_lr) {
    //1文字送信 (ポーリングのみ — 割り込みが止まっていても動作する)
    #define HF_PUTC(c) do { while (!uart_is_writable(UART_ID)); uart_putc_raw(UART_ID, (c)); } while (0)
    #define HF_PUTS(s) do { const char* p = (s); while (*p) HF_PUTC(*p++); } while (0)
    #define HF_PUTHEX(v) do { \
        uint32_t x = (v); \
        for (int i = 28; i >= 0; i -= 4) { \
            uint32_t d = (x >> i) & 0xF; \
            HF_PUTC(d < 10 ? '0' + d : 'A' + d - 10); \
        } \
    } while (0)
    //例外スタックフレーム: R0,R1,R2,R3,R12,LR,PC,xPSR (FPUコンテキストはさらに後ろに積まれる)
    uint32_t cfsr = *(volatile uint32_t*)0xE000ED28;//SCB CFSR (障害種別)
    uint32_t core = *(volatile uint32_t*)0xD0000000;//SIO CPUID (0/1) ※オフセット0
    watchdog_disable();
    HF_PUTC('\n');
    HF_PUTS("HF core=");
    HF_PUTC('0' + core);
    HF_PUTS(" pc=0x");
    HF_PUTHEX(frame[6]);
    HF_PUTS(" lr=0x");
    HF_PUTHEX(frame[5]);
    HF_PUTS(" r0=0x");
    HF_PUTHEX(frame[0]);
    HF_PUTS(" r1=0x");
    HF_PUTHEX(frame[1]);
    HF_PUTS(" r2=0x");
    HF_PUTHEX(frame[2]);
    HF_PUTS(" r3=0x");
    HF_PUTHEX(frame[3]);
    HF_PUTS(" r12=0x");
    HF_PUTHEX(frame[4]);
    HF_PUTS(" xpsr=0x");
    HF_PUTHEX(frame[7]);
    HF_PUTS(" sp=0x");
    HF_PUTHEX((uint32_t)frame);
    HF_PUTS(" exc_lr=0x");
    HF_PUTHEX(exc_lr);
    HF_PUTS(" cfsr=0x");
    HF_PUTHEX(cfsr);
    HF_PUTC('\n');
    #undef HF_PUTC
    #undef HF_PUTS
    #undef HF_PUTHEX
    for (;;) {
        iotpad_led_toggle();//GP2の基板LEDを約8Hz点滅 ※ハードフォールト中はメインループが止まりCYW43 (内蔵LED) は操作不可のためGP2を使用
        busy_wait_us(60000);
    }
}
//例外フレームを取得してから報告に渡す (naked: スタックフレームの位置を壊さない)
//例外フレームは割り込み発生時のアクティブスタック (MSPまたはPSP) に積まれるため、
//EXC_RETURN (LR) のビット2で使用中のスタックを選択する
//※Cortex-M0+ (pico/pico_w) はIT命令やtst即値が使えないためレジスタ比較+条件分岐で記述
// (この記述はARMv7-MのRP2350 (pico2/pico2_w) でもそのまま動作する)
void __attribute__((naked)) isr_hardfault(void) {
    __asm volatile (
        "mov r0, lr\n"
        "mov r1, #4\n"
        "tst r0, r1\n"//EXC_RETURN bit2: 0=例外フレームはMSP、1=PSP
        "beq 1f\n"
        "mrs r0, psp\n"
        "b 2f\n"
        "1:\n"
        "mrs r0, msp\n"
        "2:\n"
        "mov r1, lr\n"//EXC_RETURN
        "b hardfault_report\n"
    );
}

//UART診断出力は使用しない (BASICのUART入出力自体は維持)
void iotpad_dbg_str(const char* s) {
    (void)s;
}

void on_uart_rx() {
    while (uart_is_readable(UART_ID)) {
        uint8_t ch = uart_getc(UART_ID);
        if (ch == ESC) {
            _g.key_flg_esc = (_g.uartmode_rxd & 2) == 0; // 1.2b41
        }
        if (_g.uartmode_rxd & 1) {
            key_pushc(ch);
        }
    }
}

//0番のプログラムの先頭行の先頭が @ARUN かどうか
bool is_arun() {
    //0番のプログラムデータ
    //行番号0、行番号1、行の文字数、行の内容...とデータが入っているので、index3からチェックする(行番号1*256+行番号0=行番号)
    const uint8_t* flash = get_flash(calc_flash_offset(0));
    uint8_t arun[] = "@ARUN";
    for (int i = 0; arun[i] != '\0'; i++) {
        if (arun[i] != flash[i + 3]) {
            return false;
        }
    }
    return true;
}

void pico_init() {
    static repeating_timer_t out;
    board_init();

    //flashに保存されたビデオモードで起動する (SWITCHで最後に選択したモード)
    video_output_mode = get_video_mode_config();
    _g.display_mode = video_output_mode;

    vreg_set_voltage(VREG_VSEL);
    sleep_ms(10);//電圧が安定してからクロックを上げる (mlorenzatiのhello_dviデモと同じ)
    // Run system at TMDS bit clock (DVI/TFT) or NTSC clock (NTSC/WEB)
    if (video_clock_is_ntsc()) {
        set_sys_clock_khz(NTSC_CLOCK_KHZ, true);
    } else {
        set_sys_clock_khz(VIDEO_BIT_CLK_KHZ, true);
    }

    stdio_uart_init();//クロックを変えてから初期化する
    // uart_set_hw_flow(UART_ID, false, false);//いる？
    // uart_set_fifo_enabled(UART_ID, false);
    irq_set_exclusive_handler(UART_IRQ, on_uart_rx);
    irq_set_enabled(UART_IRQ, true);
    uart_set_irq_enables(UART_ID, true, false);
    gpio_pull_up(UART_TX_PIN);
    gpio_pull_up(UART_RX_PIN);

    //Pico 2 Wでは基板LED(GPIO25)はWiFi SPIバスのためGPIO操作禁止 (常時点灯はWiFi初期化後にiotpad_led_setで行う)

    // init host stack on configured roothub port
    tuh_init(BOARD_TUH_RHPORT);
    //USBホスト割込みはTinyUSB/Pico SDKの既定優先度 (0x80) を使う。
    //0x20へ引き上げると、NTSC走査線割込み (0) に次いでメイン処理より先にUSB割込みが
    //連続実行され、キーボード列挙中にカーソル表示とキー入力が長時間停止する。
    irq_set_priority(USBCTRL_IRQ, 0x80);
    tuh_task();//消すと起動時にキーボード接続していた時に、認識しない時がある？
    add_repeating_timer_us(-16666, timer, NULL, &out);//60FPS
    //USBホスト処理を1ms専用タイマーで実行し、60Hz表示処理と分離する
    static repeating_timer_t usb_timer_obj;
    add_repeating_timer_us(1000, usb_timer, NULL, &usb_timer_obj);
    //ウォッチドッグ: core0が固まったら自動再起動する (timer()でfeedする)
    watchdog_enable(WATCHDOG_TIMEOUT_MS, true);
    //Pico 2 W: WiFi初期化はmain()のichigojam_init()後に行う (画面表示を優先するため)
}

#if !MILKJAM_USE_HSTX
//PicoDVIビルド: core1は起動時に音声ホストとして立ち上がる (core1_psg_dvi_entry)。
//DVI開始通知はメモリフラグ+SEV/WFEで行う。通常FIFOはflash_safe_executeの
//core1ロックアウトが使用するため、混用すると開始コマンドを読み捨てられる。
#define PICODVI_CORE1_CMD_RUN 1
static volatile uint32_t picodvi_core1_cmd = 0;
static volatile bool picodvi_boot_dvi = false;
static bool picodvi_core1_launched = false;

//core1エントリ: 音声アラームプールを設定し、DVI起動時はTMDSエンコードループへ入る
//NTSC/TFT起動時はDVI開始指示 (picodvi_init) をメモリフラグで待つ。
//DVI停止中もcore1はTMDSループのキュー待ちでブロックされたままなので、
//音声タイマー割込みは引き続きcore1で動く (PSGはNTSC/TFTモードで使用可能)
static void core1_psg_dvi_entry() {
    //SAVE/KBD/設定保存中はFIFO割込みでcore1をロックアウトし、XIP停止中の
    //PSG/TMDSコードフェッチを防ぐ。core1再起動時にも再登録できるよう一度解除する。
    multicore_lockout_victim_deinit();
    flash_safe_execute_core_init();
    psg_audio_core1_setup();
    if (picodvi_boot_dvi) {
        core1_main();//dvi_register_irqs+dvi_start+TMDSループ (戻らない)
    }
    while (!picodvi_core1_cmd) {
        //WFEはSEVを取りこぼしてSAVE要求を処理しないまま眠ることがあるため常時ポーリング
        core1_flash_poll();
        tight_loop_contents();
    }
    picodvi_core1_cmd = 0;
    __dmb();
    core1_main();
}

void picodvi_init() {
    dvi0.timing = &DVI_TIMING;
    dvi0.ser_cfg = DVI_DEFAULT_SERIAL_CONFIG;//CMakeLists.txtでpico_sock_cfg (Pico DVI sockピン: GP12-19) を指定
    dvi0.scanline_callback = core1_scanline_callback;
    //※pio_set_gpio_baseは不要: Pico 2 W (RP2350A) のDVIピンはGP12-19でPIOのGPIO窓 (既定0-31) に収まる
    //(RP2350AはPICO_PIO_USE_GPIO_BASE=0。GPIO32以降がないためPIO窓の移動機能自体が無効)
    dvi_init(&dvi0, next_striped_spin_lock_num(), next_striped_spin_lock_num());

    // Once we've given core 1 the framebuffer, it will just keep on displaying
    // it without any intervention from core 0
    sprite_fill8(framebuf, 0x00, sizeof(framebuf));
    uint32_t* bufptr = (uint32_t*)framebuf;
    for (int i = 0; i < SCANLINE_INIT; i++) {
        queue_add_blocking_u32(&dvi0.q_colour_valid, &bufptr);
        bufptr += FRAME_BYTES_PER_LINE / 4;
    }

    if (picodvi_core1_launched) {
        //待機中のcore1を起床させる (core1_main: dvi_register_irqs+dvi_start)
        picodvi_core1_cmd = PICODVI_CORE1_CMD_RUN;
        __dmb();
        __sev();
    }
    dvi_initialized = true;
}
#endif

//起動時に、保存されたモードでビデオ出力を初期化する (main()から呼ばれる)
//core1は両ビルドとも起動時に立ち上げる (PSG音声タイマーのホスト)。
//HSTXビルド: core1はHSTX DMA割込み+音声を担当し、映像開始はFIFOのSTARTコマンドで行う
//PicoDVIビルド: core1は音声を担当し、DVI起動時はTMDSエンコードループへ入る
void video_output_init() {
    sound_update_mode_gate();//ビデオモードに応じて音声 (PSG) の使用可否を設定
    dbg_str("[C0] video_output_init mode=");
    dbg_hex(video_output_mode);
    dbg_str("\r\n");
#if MILKJAM_USE_HSTX
    hstx_core1_launch();
#endif
    if (video_clock_is_ntsc()) {
#if !MILKJAM_USE_HSTX
        picodvi_boot_dvi = false;
        multicore_launch_core1(core1_psg_dvi_entry);//音声+DVI開始待機
        picodvi_core1_launched = true;
#endif
        ntsc_init();
    } else if (video_output_mode == VIDEO_MODE_TFT) {
#if !MILKJAM_USE_HSTX
        picodvi_boot_dvi = false;
        multicore_launch_core1(core1_psg_dvi_entry);
        picodvi_core1_launched = true;
#endif
        tft_start();
    } else {
#if !MILKJAM_USE_HSTX
        picodvi_boot_dvi = true;//core1が即core1_main (dvi_start) へ進むためlaunch前に決める
#endif
        dvi_backend_init();
#if !MILKJAM_USE_HSTX
        //dvi0設定 (picodvi_init) 済みであることをcore1_mainが要求するため、設定後にlaunchする
        multicore_launch_core1(core1_psg_dvi_entry);
        picodvi_core1_launched = true;
#endif
    }
}

void ichigojam_init() {
    //SCREEN_W,SCREEN_Hはグローバル変数に置換されるので、基本的にSCREEN_W等を介してアクセスする
    SCREEN_W = CHAR_MAX_COLS;
    SCREEN_H = CHAR_MAX_ROWS;
    screen_clear();

    key_clearKey();
    key_flg.caps = true;
    set_keymap(key_getKeyboardID());
    random_init();
    io_init();
    screen_clp();
    sound_init();
    uart_init_IJ();
    i2c0_init();

    int sleepflg = getSleepFlag();//起動時ボタンを押していたらtrue
    sleepflg |= is_arun();//プログラムの先頭が@ARUNならtrue
    sleepflg |= watchdog_enable_caused_reboot();//SLEEPコマンドで再起動していたらtrue
    if (!sleepflg) {
        psg_beep(10, 3);
    }
    // video_waitSync(BOOT_WAIT);
#ifdef IJB_TITLE
    for (int i = 0;; i++) { // 自動起動時は表示だけしない
        char c = IJB_TITLE[i];
        if (!c) {
            break;//NULまで出力 (タイトルが複数行でも全体を表示する)
        }
        if (!sleepflg)
            put_chr(c);
    }
#endif
    if (!sleepflg) {
        put_str("OK\n");
    }
    _g.sleepflg = sleepflg;

}

#endif
