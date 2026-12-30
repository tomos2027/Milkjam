#define IJB_PICO_NO_PRINT
#define IJB_BUILD 30//RP2350版 (SDカード/HDMI/LCD対応): VER()=16130 (GivetakeJam_P rp2350-16130準拠)
#define IJB_VER 161
#include "all_includes.h"

#ifdef MILKJAM_BOOT_TRACE
#define BOOT_TRACE(stage) trace_stage(stage)
#define BOOT_TRACE_ONCE(flag, stage) do { \
    if (!(flag)) { \
        (flag) = 1; \
        BOOT_TRACE(stage); \
    } \
} while (0)
#else
#define BOOT_TRACE(stage) ((void)0)
#define BOOT_TRACE_ONCE(flag, stage) ((void)0)
#endif

STATIC void exec(char* s) {
    key_flg.bkinsert = key_flg.insert;
    key_flg.insert = 1;

    _g.screen_insertmode = 1;
    _g.key_flg_esc = 0;
    screen_showCursor(0);
    int res = basic_execute(s);
    if (_g.cursory == -1)
        _g.cursory = 0;
    if (res == BASIC_RESULT_EXECUTE && !noresmode) {// stop, exec, edit, err
        put_str("OK\n");
    }
#ifndef IJB_USE_EXCEPTION // 例外使うときには使わないコード
    if (res == BASIC_RESULT_STOP_OR_ERR) { // 1.3b4 エラー停止の時だけ、キークリア
        key_clearKey();
    }
#endif

    key_flg.insert = key_flg.bkinsert;
}

int main() {
    pico_init();
    BOOT_TRACE("pico");
    video_output_init();
    BOOT_TRACE("video");
    ichigojam_init();
    BOOT_TRACE("ij");
#ifndef MILKJAM_MINIMAL_NTSC
    //Pico W: タイトル表示後にWiFi初期化+自動接続 (IOTPAD)
    //※cyw43_arch_initのファームウェアロード(~1-2秒)は画面を維持したまま実行される
    //  (NTSC割り込みが最優先のため表示は生きている。SSID未保存なら何もしない)
    iotpad_wifi_bootinit();
    BOOT_TRACE("wifi");
    //PICO2内蔵LED: ブート時ハートビートシーケンス (HDMI=2回点滅、NTSC=3回点滅+3秒消灯→正常/エラー表示)
    //※cyw43_arch_init成功後にLEDを操作できるため、iotpad_wifi_bootinit()の後で呼ぶ
    heartbeat_boot_sequence();
    BOOT_TRACE("heartbeat");
    //Pico W: IOTPADセンサー初期化 (I2Cバスはichigojam_init内のi2c0_initでGP4/5設定済み)
    iotpad_sensors_init();
    BOOT_TRACE("sensors");
    //Pico W: IOTPAD OLED初期化 (SSD1306 128x64)
    iotpad_oled_init();
    BOOT_TRACE("oled");
#endif

    char* linebuf = (char*)ram + OFFSET_RAM_LINEBUF;
    if (*linebuf) {
        if (_g.cursory == -1) { // 1.4.1 前にもってくる
            _g.cursory = 0;
        }
        if (!noresmode) {
            if (!_g.err) {
                _g.err = ERR_COMPLEX_EXPRESSION;
            }
            basic_printError();
        }
        // from exec
        key_clearKey(); // 1.3b4 エラー停止の時だけ、キークリア

        key_flg.insert = key_flg.bkinsert;
    }
    BOOT_TRACE("preloop");
#ifdef MILKJAM_BOOT_TRACE
    uint8_t trace_loop = 0;
    uint8_t trace_cursor = 0;
    uint32_t trace_report_last = 0;
#endif
    uint32_t web_loop_last = to_ms_since_boot(get_absolute_time());
    while (1) {
        BOOT_TRACE_ONCE(trace_loop, "loop");
#ifdef MILKJAM_BOOT_TRACE
        trace_main_loops++;
#endif
        uint32_t web_loop_now = to_ms_since_boot(get_absolute_time());
        //診断: メインループ周回時間の最大値を1秒ごとに公開 (OLEDに表示)。
        //セクション別の最大所要時間とタイマー割込み時間 (is) も比較し、
        //最も時間を消費した処理のタグをOLEDに表示する
        {
            static uint32_t loop_max = 0, loop_win = 0;
            if (web_loop_now - web_loop_last > loop_max) loop_max = web_loop_now - web_loop_last;
            if (web_loop_now - loop_win >= 1000) {
                //L = メインループ周回時間の最大値 (ループ停滞そのもの)。
                //タグ = 最悪セクション (ループ内の各処理の最大。割込みによる
                //先取り時間はセクションに含まれないため、Lが大きくてもタグが
                //小さい場合は割込み (is=タイマー/CYW43非同期処理) が原因)
                uint32_t worst = iotpad_diag_isr_us;
                int worst_idx = -1;
                for (int i = 0; i < 10; i++) {
                    if (iotpad_diag_sec_max[i] > worst) { worst = iotpad_diag_sec_max[i]; worst_idx = i; }
                    iotpad_diag_sec_max[i] = 0;
                }
                iotpad_diag_loop_ms = loop_max;
                iotpad_diag_worst_idx = (int8_t)worst_idx;
                kbd_diag_rx_to_pop_max_us = 0;
                kbd_diag_pop_to_echo_max_us = 0;
                kbd_diag_echo_to_scan_max_us = 0;
                kbd_diag_activity = 0;
                loop_max = 0;
                loop_win = web_loop_now;
            }
        }
        web_loop_last = web_loop_now;
#ifdef MILKJAM_BOOT_TRACE
        if (web_loop_now - trace_report_last >= 1000) {
            trace_report_last = web_loop_now;
            trace_puts("\r\nBT stat");
            trace_kv("t", web_loop_now);
            trace_kv("loop", trace_main_loops);
            trace_kv("usb", trace_usb_ticks);
            trace_kv("tmr", trace_timer_ticks);
            trace_kv("irq", ntscv_debug_irq_count());
            trace_kv("seq", ntscv_frame_seq);
            trace_kv("hook", trace_hook_ticks);
            trace_kv("copy", trace_copy_ticks);
            trace_kv("ready", tvram_shadow_ready);
            trace_kv("cur", _g.cursorflg);
            trace_kv("key", (uint8_t)*keybuf);
            trace_kv("diag", ntsc_diag_error);
            trace_kv("va", video_active());
            trace_puts("\r\n");
        }
#endif
        //HSTX映像チェーンの自己修復 (timer()が停止検知したときのみ動く)
        IOTPAD_DIAG_TIME(2, hstx_selfheal_tick());
        //USBホスト処理は1ms専用タイマー (usb_timer) のみで実行する。
        //ここで割込みを禁止してtuh_taskを呼ぶと、キーボード列挙中にNTSCのDMA割込みまで
        //長時間停止し、カーソル表示とキー入力が約30秒遅れる。
        //キー入力の処理を重い定期処理 (OLED/WiFi/センサー等) の前に移動:
        //エコーが定期処理の完了待ちで遅れる (数文字溜まって一気に表示される) のを防ぐ。
        //溜まっている分は1周で全部処理する (RETURNで中断、次の周期へ)
        IOTPAD_DIAG_TIME(1, {
        screen_showCursor(1);
        BOOT_TRACE_ONCE(trace_cursor, "cursor");
        IJB_random(1);
        bool any_key = false;
        int ch;
        while ((ch = key_getKey()) > 0) {
            any_key = true;
            if (_g.uartmode_txd & 4) { // 1.2b62 UART echo back
                uart_putc(ch); // 1.3b2
            }
            if (ch == ESC) {
                continue;
            }
            _g.screen_insertmode = key_flg.insert;
            screen_putc(ch);
            //キー取出し→エコーと、エコー→行走査の区間を測定する
            uint32_t echo_now = time_us_32();
            uint32_t echo_dt = echo_now - kbd_diag_pop_us;
            if (echo_dt > kbd_diag_pop_to_echo_max_us) kbd_diag_pop_to_echo_max_us = echo_dt;
            if (video_output_mode == VIDEO_MODE_DVI && dvi_backend_active()) {
                if (!kbd_diag_echo_pending) {
                    int row_h = FONT_SIZE << _g.screen_big;
                    int top = MARGIN_HEIGHT + _g.cursory * row_h;
                    if (top >= 0 && top + row_h <= FRAME_MAX_HEIGHT) {
                        kbd_diag_echo_top = top;
                        kbd_diag_echo_bottom = top + row_h;
                        kbd_diag_echo_us = echo_now;
                        kbd_diag_echo_pending = 1;
                    }
                }
            } else {
                kbd_diag_echo_pending = 0; //DVI以外では行走査測定を持ち越さない
            }
            if (ch == RETURN) {
                uint8* s = screen_gets();
                if (*s == '\'') { // 1.1b14
                } else if (*s != 0) {
                    uint8 i;
                    for (i = 0; i < N_LINEBUF; i++) {
                        linebuf[i] = s[i];
                        if (!s[i])
                            break;
                    }
                    if (s[i]) {
                        //					put_str("Too long line\n");
                        put_str("Too long\n"); // 1.2b45
                    } else {
                        linebuf[i] = 0; // いっぱいまで入れるとバグっていた 1.2b32
                        exec(linebuf);
                    }
                }
                break; //RETURN後は残りの定期処理を実行してから次の周期へ
            }
        }
        if (any_key && video_output_mode == VIDEO_MODE_DVI && dvi_backend_active()) {
            //HDMI: 入力エコーを同フレームで表示する (60Hzタイマーの次の全面コピーを待つと
            //表示が1フレーム遅れて感じるため、カーソル行の走査線のみ即時再描画する)。
            //再描画は文字ごとではなくループ1周につき1回に集約し、滞留時の負荷を抑える
            int row_h = FONT_SIZE << _g.screen_big;
            int top = MARGIN_HEIGHT + _g.cursory * row_h;
            if (top >= 0 && top + row_h <= FRAME_MAX_HEIGHT) {
                for (int sl = top; sl < top + row_h; sl++) {
                    vram_to_framebuf_scanline(sl, _g.cursorflg);
                }
            }
        }
        });
        IOTPAD_DIAG_TIME(3, iotpad_wl_led_apply());//PICO2内蔵LED: timer()からのハートビート/診断希望状態を反映 (CYW43操作はメインスレッド限定)
#ifndef MILKJAM_MINIMAL_NTSC
        IOTPAD_DIAG_TIME(4, iotpad_wifi_tick());//Pico W: WiFi再接続・NTP開始・状態LEDの管理 (IOTPAD)
        //※async contextと同期する処理を含むためメインスレッドからのみ呼ぶ (割り込み内は禁止)
        IOTPAD_DIAG_TIME(5, iotpad_web_tick());//Pico W: Web表示モードの画面転送タイマー鎖の自己修復 (ext_web.h)
        //TFTモードでSDON中 (SDがSPI1占有中) も画面を更新する: 60Hzタイマーのtft_updateはSDON中
        //スキップするため、このメインライン描画が代わりを務める (SPI1をSD⇔TFTで時分割共有)
        if (video_output_mode == VIDEO_MODE_TFT && sd_pins_reserved) {
            tft_update_mainline(_g.cursorflg);
        }
        IOTPAD_DIAG_TIME(6, iotpad_sensors_read());//Pico W: IOTPADセンサー定期読み取り (1秒ごと、I2C/OneWire)
        IOTPAD_DIAG_TIME(7, iotpad_oled_update());//Pico W: IOTPAD OLED定期更新 (IOTPAD)
        IOTPAD_DIAG_TIME(8, iotpad_tb_tick());//Pico W: ThingsBoard自動送信 (IOTPAD)
#endif
        IOTPAD_DIAG_TIME(9, if (_g.sleepflg) {
            _g.sleepflg = 0;
            //自動起動時は2秒待ってから、ESCが押されていなかったらプログラムを実行する
            //2秒待つのはロボットに差したときなどにいきなり動かないためと、USBキーボードの接続をするため
            //ESCで実行しないのはARUNとSLEEPを組み合わせると一生操作できない状態になるので、その対策
            sleep_ms(2000);
            int ch = key_getKey();
            if (ch == ESC) {
                psg_beep(10, 3);
                put_str("Break\n");
            } else {
                *linebuf = 1;
                exec("LRUN");
            }
        });
        // __wfe();
    }
    __builtin_unreachable();
}