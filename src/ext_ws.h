//LED(WS2812B)の仕様は https://akizukidenshi.com/goodsaffix/WS2812B_20200225.pdf 参照

#ifndef __EXT_WS_H__
#define __EXT_WS_H__
#include "all_includes.h"
#include "hardware/pio.h"
#include "pico/cyw43_arch.h"//WS.LED 0 (内蔵LED) 制御用
#include "ws2812.pio.h"

//WS2812B-2020以降のリセット時間は>280µsのものがあるためマージンを取る
#define WS_RESET_US 500

//===== WS.LED送信 (PIO) =====
//通常はPIOステートマシンでWS2812波形を生成する (pico-examples公式プログラム、1bit=1.25µs)。
//CPUは送信FIFOを埋めるだけで、割込みを止めないためDVI/NTSC/TFTの表示やUSBキーボードが乱れない。
//
//PIOはpio1固定で使用する (pio_claim_free_sm_and_add_programの全PIO走査は不可):
//DVIモードはpio0のSM0-2を占有しており、pio0の空きSM (SM3) にプログラムを置くと
//DVIのPIOプログラム領域と衝突する。pio1は全モードで未使用のため、
//全ポートピン (GP2/8/9/10/11/22/21) が使用できる。

static PIO ws_pio;       //pio1固定
static uint ws_pio_sm;
static uint ws_pio_offset;
static int ws_pio_state; //0=未初期化、1=使用可、-1=確保失敗
static bool ws_pio_invert_patched = false; //PIO命令メモリへ適用済みの反転状態 (WS.SETUP invert)

static bool ws_pio_init(void) {
    if (ws_pio_state != 0) {
        return ws_pio_state > 0;
    }
    ws_pio = pio1;
    ws_pio_sm = pio_claim_unused_sm(ws_pio, false);
    if (ws_pio_sm < 0 || !pio_can_add_program(ws_pio, &ws2812_program)) {
        ws_pio_state = -1;
        return false;
    }
    ws_pio_offset = pio_add_program(ws_pio, &ws2812_program);
    ws_pio_state = 1;
    return true;
}

//ピンをPIOに接続してSMを起動し、アイドルレベルを保持したままリセット時間を作る
//(invert=1時はアイドルHi。SM停止中もstall命令のside-setが出力され続けるため反転アイドルを維持)
static void ws_pio_configure(uint8 pin, bool invert) {
    //SIO出力の残存状態に関わらず、PIO切替前に確実にアイドルレベルへ
    gpio_put(pin, invert);
    gpio_set_dir(pin, GPIO_OUT);
    pio_sm_set_enabled(ws_pio, ws_pio_sm, false);
    pio_sm_clear_fifos(ws_pio, ws_pio_sm);
    pio_sm_restart(ws_pio, ws_pio_sm);
    //信号反転: side-setビット (bit12) をXORしてPIOプログラムの波形極性を反転する
    //(本プログラムは全命令がside-set 1bitを持つため全命令への一様なXORで良い。
    // 命令メモリはプログラム共用なので適用状態を追跡し、変化した時だけ書込む)
    if (ws_pio_invert_patched != invert) {
        for (uint i = 0; i < ws2812_program.length; i++) {
            ws_pio->instr_mem[ws_pio_offset + i] ^= 0x1000;
        }
        ws_pio_invert_patched = invert;
    }
    ws2812_program_init(ws_pio, ws_pio_sm, ws_pio_offset, pin, 800000.0f, false);
    gpio_set_drive_strength(pin, GPIO_DRIVE_STRENGTH_12MA);//5Vテープ向けに信号マージンを確保
    gpio_set_slew_rate(pin, GPIO_SLEW_RATE_FAST);
    sleep_us(WS_RESET_US); //リセット信号 (WS2812B-2020世代のTreset>280µsにマージン)
}

static void ws_pio_release(uint8 pin, bool invert) {
    pio_sm_set_enabled(ws_pio, ws_pio_sm, false);
    pio_sm_clear_fifos(ws_pio, ws_pio_sm);
    gpio_init(pin);//通常GPIO (OUT/LEDコマンド) に戻す
    gpio_set_dir(pin, GPIO_OUT);
    gpio_put(pin, invert); //アイドルレベル (反転時はHi)
}

//===== フォールバック (PIO確保失敗時のみ) のbit-bangタイミング =====
//1クロックの時間は動作モードにより異なる (DVI/TFT:270MHz=約3.7ns、NTSC:157.5MHz=約6.3ns)
//100nsあたりのNOP数: 270MHz→27個、157.5MHz→16個
#define NOP5_270 __asm volatile("nop");__asm volatile("nop");__asm volatile("nop");__asm volatile("nop");__asm volatile("nop");
#define NOP2_270 __asm volatile("nop");__asm volatile("nop");
#define NOP4_1575 __asm volatile("nop");__asm volatile("nop");__asm volatile("nop");__asm volatile("nop");
#define SLEEP_100NS_DVI NOP5_270 NOP5_270 NOP5_270 NOP5_270 NOP5_270 NOP2_270 //27 nop=約100ns (270MHz)
#define SLEEP_100NS_NTSC NOP4_1575 NOP4_1575 NOP4_1575 NOP4_1575 //16 nop=約102ns (157.5MHz)

//WS2812B (800kHz) の1ビット分のNOPグループ (1グループ=約100ns)
//規格: T0H 0.40µs / T1H 0.80µs / T0L 0.85µs / T1L 0.45µs (各±0.15µs)
//関数呼び出し・ループのオーバーヘッドはLow側に加算されるため、Lowは短めに設定する
//(IchigoJam-RP2040Zeroのフォールバック実装と同一の波形)
#define WS_HIGH_0_DVI SLEEP_100NS_DVI SLEEP_100NS_DVI SLEEP_100NS_DVI SLEEP_100NS_DVI
#define WS_HIGH_1_DVI SLEEP_100NS_DVI SLEEP_100NS_DVI SLEEP_100NS_DVI SLEEP_100NS_DVI SLEEP_100NS_DVI SLEEP_100NS_DVI SLEEP_100NS_DVI SLEEP_100NS_DVI
#define WS_LOW_0_DVI SLEEP_100NS_DVI SLEEP_100NS_DVI SLEEP_100NS_DVI SLEEP_100NS_DVI SLEEP_100NS_DVI SLEEP_100NS_DVI SLEEP_100NS_DVI
#define WS_LOW_1_DVI SLEEP_100NS_DVI SLEEP_100NS_DVI SLEEP_100NS_DVI
#define WS_HIGH_0_NTSC SLEEP_100NS_NTSC SLEEP_100NS_NTSC SLEEP_100NS_NTSC SLEEP_100NS_NTSC
#define WS_HIGH_1_NTSC SLEEP_100NS_NTSC SLEEP_100NS_NTSC SLEEP_100NS_NTSC SLEEP_100NS_NTSC SLEEP_100NS_NTSC SLEEP_100NS_NTSC SLEEP_100NS_NTSC
#define WS_LOW_0_NTSC SLEEP_100NS_NTSC SLEEP_100NS_NTSC SLEEP_100NS_NTSC SLEEP_100NS_NTSC SLEEP_100NS_NTSC SLEEP_100NS_NTSC
#define WS_LOW_1_NTSC SLEEP_100NS_NTSC SLEEP_100NS_NTSC SLEEP_100NS_NTSC

static uint8 ws_pin;

//1ビット送信 (フォールバック用、invert=1で波形を完全反転)
//bit=1: High 約810ns + Low 約450ns、bit=0: High 約400ns + Low 約800ns (invert=0時)
//パルス開始/終了レベルはbitに依存させない (正相=開始Hi/終了Lo、反転=開始Lo/終了Hi)
static void __noinline __not_in_flash_func(wsled_send_one_signal_270) (bool bit, bool invert) { //DVI/TFTモード (270MHz)
    gpio_put(ws_pin, !invert);
    if (bit) { WS_HIGH_1_DVI } else { WS_HIGH_0_DVI }
    gpio_put(ws_pin, invert);
    if (bit) { WS_LOW_1_DVI } else { WS_LOW_0_DVI }
}

static void __noinline __not_in_flash_func(wsled_send_one_signal_1575) (bool bit, bool invert) { //NTSCモード (157.5MHz)
    gpio_put(ws_pin, !invert);
    if (bit) { WS_HIGH_1_NTSC } else { WS_HIGH_0_NTSC }
    gpio_put(ws_pin, invert);
    if (bit) { WS_LOW_1_NTSC } else { WS_LOW_0_NTSC }
}

//===== WS.MODEピクセル取得 =====
//RGB332 (RRRGGGBB) → 8bit G/R/B展開 (3bit値 v<<5|v<<2|v>>1: 7→255、2bit値 v<<6|v<<4|v<<2|v: 3→255)
static void ws_rgb332_expand(uint8 v332, uint8* g, uint8* r, uint8* b) {
    uint8 r3 = (v332 >> 5) & 7, g3 = (v332 >> 2) & 7, b2 = v332 & 3;
    *r = (uint8)((r3 << 5) | (r3 << 2) | (r3 >> 1));
    *g = (uint8)((g3 << 5) | (g3 << 2) | (g3 >> 1));
    *b = (uint8)((b2 << 6) | (b2 << 4) | (b2 << 2) | b2);
}

//WS.LEDのLED番号k (0起点) に対応するピクセルデータを現在のモードで取得
//(オフセット以降から読む。PIO/ビットバング両経路で共用)
static void ws_fetch_px(int k, uint8* g, uint8* r, uint8* b) {
    int o = ws_data_offset;
    if (ws_data_mode == WS_MODE_BUFFER) {
        const uint8_t* p = ws_matrix_buf + (size_t)(o + k) * 3;
        *g = p[0]; *r = p[1]; *b = p[2];
    } else if (ws_data_mode == WS_MODE_RGB888) {
        int idx = o + k * 3;
        *g = (uint8)*basic_getArrayPtr(idx);
        *r = (uint8)*basic_getArrayPtr(idx + 1);
        *b = (uint8)*basic_getArrayPtr(idx + 2);
    } else if (ws_data_mode == WS_MODE_RGB332X2) {
        int16 v = *basic_getArrayPtr(o + k / 2);
        uint8 v332 = (k & 1) ? (uint8)(v >> 8) : (uint8)v; // 偶数px=下位バイト、奇数px=上位バイト
        ws_rgb332_expand(v332, g, r, b);
    } else { // WS_MODE_RGB332
        uint8 v332 = (uint8)*basic_getArrayPtr(o + k);
        ws_rgb332_expand(v332, g, r, b);
    }
}

//PIO確保失敗時のみ使う従来方式 (割込み禁止区間がある)
static void __noinline __not_in_flash_func(ws_bitbang_out) (int nled, int repeat, bool invert) {
    bool is_ntsc = video_clock_is_ntsc(); //NTSC/WEBは157.5MHz動作 (bit-bangフォールバック時のNOP数)
    gpio_init(ws_pin);
    gpio_set_dir(ws_pin, GPIO_OUT);
    gpio_set_drive_strength(ws_pin, GPIO_DRIVE_STRENGTH_12MA);
    gpio_set_slew_rate(ws_pin, GPIO_SLEW_RATE_FAST);
    gpio_put(ws_pin, invert); //アイドルレベル (反転時はHi)
    sleep_us(WS_RESET_US); //リセット信号
    //repeat分を1つの割込み禁止区間で連続送信 (フレーム間にリセットが入らずテープ長分タイル状に繰り返す)
    int save = save_and_disable_interrupts();
    for (int i = 0; i < repeat; i++) {
        for (int k = 0; k < nled; k++) {//1つのLEDにつきG/R/B 3バイト (WS.MODEに応じたソース)
            uint8 g, r, b;
            ws_fetch_px(k, &g, &r, &b);
            if (ws_out_bright != 255) { //WS.BRIGHTNESS / NEO.BRIGHTNESS
                uint32_t m = ws_out_bright + 1;
                g = (uint8)((g * m) >> 8);
                r = (uint8)((r * m) >> 8);
                b = (uint8)((b * m) >> 8);
            }
            uint8 rgb[3] = { g, r, b }; //GRB順 (MSBファースト)
            for (int j = 0; j < 3; j++) {
                for (int bi = 7; bi >= 0; bi--) {
                    bool bit = (rgb[j] >> bi) & 0x01;
                    if (is_ntsc) {
                        wsled_send_one_signal_1575(bit, invert);
                    } else {
                        wsled_send_one_signal_270(bit, invert);
                    }
                }
            }
        }
    }
    restore_interrupts(save);
    gpio_put(ws_pin, invert); //アイドルレベルへ戻す (反転時はHi)
    //長い割込み禁止中はDMAリングの再構築 (compose) が止まり、復帰後の
    //合流処理では1スロットしか進められずarm_nextが実再生位置からずれる。
    //ずれは自己修復しないため (VSYNCが内容に対してずれた位置に合成され、
    //映像がロールしたまま次のntscv_initまで復旧しない)、ここでDMAリングを
    //フィールド先頭から再構成する (ntscv_resync: PWM/DMAを止めないソフトリセット)
    if (ntsc_active()) {
        ntscv_resync();
    }
    sleep_us(WS_RESET_US); //終端のリセット (ラッチ)
}

//WS.LED 0: Pico 2 Wの内蔵LED (CYW43 WL_GPIO0) を制御する
//単色LEDのため色データは配列[0]-[2] (G/R/B) のいずれかが0でなければ点灯として扱う
//trueの間はWiFi状態表示 (iotpad_wifi_update_status_led) によるLED書換を抑止する
static bool ws_builtin_led_override = false;

//WS.LED port,n[,repeat] (4K版: ポート選択式+拡張配列変数対応+WS.MODEピクセルモード)
//port: 0=内蔵LED (CYW43)、1-6=OUT1-6、7=LED/GP2、9-11=OUT9-11 (IN2/IN3/IN4共有ピン)
//(OUT8=IN1のみWS.LEDからは指定不可: 7がLED (GP2) に割り当てられているため)
//n: LED数、repeat: 送信回数。色データはWS.MODEのモード/オフセットに従って読み込む
static void __noinline ws_out(int port, int nled, int repeat) {
    if (port == 0) {
#ifdef MILKJAM_NO_WIFI
        return; //非WiFiボード (pico/pico2): 内蔵LED (CYW43) は無効
#endif
        bool on = (*basic_getArrayPtr(0) | *basic_getArrayPtr(1) | *basic_getArrayPtr(2)) != 0;
        ws_builtin_led_override = on;
        cyw43_arch_lwip_begin();
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, on);
        cyw43_arch_lwip_end();
        return;
    }
    if (port < 1 || port > 11 || port == 8 || nled < 1 || repeat < 1) {
        return;
    }
    //WS.MODEのモード/オフセットに応じた残りピクセル数へ自動切詰め
    if (ws_data_mode == WS_MODE_BUFFER) {
        int avail = WS_BUFFER_PIXELS - ws_data_offset;
        if (nled > avail) nled = avail;
    } else if (ws_data_mode == WS_MODE_RGB888) {
        int avail = (IJB_SIZEOF_ARRAY_MAX - ws_data_offset) / 3;
        if (nled > avail) nled = avail;
    } else if (ws_data_mode == WS_MODE_RGB332X2) {
        int avail = (IJB_SIZEOF_ARRAY_MAX - ws_data_offset) * 2;
        if (nled > avail) nled = avail;
    } else { // WS_MODE_RGB332
        int avail = IJB_SIZEOF_ARRAY_MAX - ws_data_offset;
        if (nled > avail) nled = avail;
    }
    if (nled < 1) return; //オフセット以降にデータがない
    if (ws_setup_leds > 0 && nled > ws_setup_leds) {
        nled = ws_setup_leds; //WS.SETUPで設定したLED数上限へ切詰め (上限超過分のLEDは色を保持)
    }
    ws_pin = out_pins[port - 1];
    if (sd_pin_reserved(ws_pin)) {
        return;//SD動作中の共有ピン (OUT1/3/4) はWS2812出力禁止
    }
    bool inv = ws_setup_invert != 0; //WS.SETUP invert (内蔵LEDは上で処理済みのため常に正相)
    if (!ws_pio_init()) { //PIOを確保できない場合のみ従来方式
        ws_bitbang_out(nled, repeat, inv);
        return;
    }
    //PIO送信中は映像DMA以外の割込みをマスクする (SAVE/DISTANCEと同じNVIC方式)。
    //60Hzタイマ (表示更新+tuh_task) 等の長い割込みがFIFO補給を止めると、
    //TX FIFO (8語=240µs) が枯渇してSMがstall命令で停止し、データ線が
    //テープのリセット閾値以上LOWになり疑似リセットが発生する。
    //すると残りのデータがLED 0から再ラッチされ、パターンがランダムな
    //オフセットで重複点灯する (LED数が多い=送信が長いほど発生しやすい)。
    //映像DMA割込み (DMA_IRQ_0/1) は動作継続。60Hzタイマが送信中 (~2ms) 一時停止する
    //ためNTSC表示が一瞬静止するがDMA信号は継続し、復帰後にmerge経路で自動同期する
    uint32_t nvic_state = NVIC_EN_GET();
    NVIC_EN_CLR(nvic_state & ~((1u << DMA_IRQ_0) | (1u << DMA_IRQ_1)));
    ws_pio_configure(ws_pin, inv);//この中でリセットを出す
    //repeat回数分、リセットを挟まず連続送信する (公式IchigoJam仕様:
    //n個分のパターンが後続LEDへ流れて、テープ長分タイル状に繰り返される。
    //repeatでも毎回オフセットから同じデータを再読み込みする)
    for (int i = 0; i < repeat; i++) {
        for (int k = 0; k < nled; k++) {
            uint8 g, r, b;
            ws_fetch_px(k, &g, &r, &b);
            if (ws_out_bright != 255) { //WS.BRIGHTNESS / NEO.BRIGHTNESS
                uint32_t m = ws_out_bright + 1;
                g = (uint8)((g * m) >> 8);
                r = (uint8)((r * m) >> 8);
                b = (uint8)((b * m) >> 8);
            }
            uint32_t v = ((uint32_t)g << 24) | ((uint32_t)r << 16) | ((uint32_t)b << 8);
            pio_sm_put_blocking(ws_pio, ws_pio_sm, v); //GRB順、MSBファースト (下位8bitは無視される)
        }
    }
    while (!pio_sm_is_tx_fifo_empty(ws_pio, ws_pio_sm)) {
        tight_loop_contents();
    }
    NVIC_EN_SET(nvic_state);
    sleep_us(WS_RESET_US + 30); //最後の1ワード (約30us) + リセット (WS_RESET_US) でラッチ
    ws_pio_release(ws_pin, inv);
}

#endif
