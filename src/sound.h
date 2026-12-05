#ifndef __SOUND_H__
#define __SOUND_H__
#include "all_includes.h"
#include "hardware/timer.h"
#include "hardware/uart.h"

#define SOUND_PIN 20

//一時デバッグ: HSTX起動経路の追跡をUART (GP0、115200) へ出力する (問題解決後に削除)
#define MILKJAM_HSTX_DBG 1
#if MILKJAM_HSTX_DBG
static void dbg_putc(char c) { uart_putc_raw(uart0, c); }
static void dbg_str(const char* s) { while (*s) dbg_putc(*s++); }
static void dbg_hex(uint32_t v) {
    for (int i = 28; i >= 0; i -= 4) {
        uint32_t d = (v >> i) & 0xF;
        dbg_putc(d < 10 ? '0' + d : 'A' + d - 10);
    }
}
#else
static void dbg_putc(char c) { (void)c; }
static void dbg_str(const char* s) { (void)s; }
static void dbg_hex(uint32_t v) { (void)v; }
#endif

// 多声PSGモード: PWMデューティ解像度 (キャリア = sysclk/1024 ≈ 154-264kHz、可聴域外)
#define SOUND_PWM_WRAP 1023
// PWM分周比は1以上256未満。HDMIの270MHzでは1MHz用の270を設定できないため、
// 256MHz以上ではカウンタを2MHzにして分周比135とし、wrapも同じ周波数から計算する。
static inline uint32_t sound_tone_counter_hz(void) {
    return clock_get_hz(clk_sys) >= 256000000u ? 2000000u : 1000000u;
}
static inline float sound_tone_clkdiv(void) {
    return (float)clock_get_hz(clk_sys) / (float)sound_tone_counter_hz();
}
// オーディオ割り込み周期はpsg_emu.hのPSG_EMU_TIMER_US (18µs ≈ 55.6kHz) を使用

static uint slice_num;
static uint16 prev_tone = 0;
// sound_multi_mode / sound_multi_play は psg_mml3.hで定義 (psg_mml3.hが先にincludeされるため)
// core0 (60FPS/USB/映像) が書き、core1 (オーディオ) が読むため volatile

//多声PSGが使用可能か (音声ISRはcore1のアラームプールで駆動する):
//HSTXビルド: core1の映像DMA割込みは軽量 (レジスタ書換のみ) なため全モードで使用可能
//PicoDVIビルド: DVIモード中のcore1はTMDSエンコードで占有されるためNTSC/TFTモードのみ
static bool psg_audio_allowed() {
#if MILKJAM_USE_HSTX
    return true;
#else
    return video_output_mode != VIDEO_MODE_DVI;
#endif
}

//音声タイマー割込みの可否ゲート (core1のISRが参照、core0がビデオモード切替時に更新)
//IRQ有効化はcore1側で行われるためNVICをcore0から触れず、フラグで制御する
static volatile bool psg_audio_gate = false;

void sound_set_multi_mode(bool on, bool by_play);//多声PSGモード切替 (後ろで定義)

//ビデオモードに応じて音声の使用可否を更新する (video_output_init/video_switch_modeから呼ぶ)
//使用不可モードへの切替時は多声モードを停止してPWMトーンモードへ戻してからゲートを閉じる
void sound_update_mode_gate() {
    bool on = psg_audio_allowed();
    if (!on) {
        sound_set_multi_mode(false, false);
    }
    psg_audio_gate = on;
}

// ===== オーディオ専用core1 =====
// PSGエンジンはcore1で動かす。core0の映像DMA割込み (優先度0) は毎チャンク
// CPUを占有するため、同じcore0/同優先度だと音声ISRが遅延しリピートタイマーが
// まとめて追いついて音が荒れる。core1の専用ハードウェアアラームなら完全に分離される。
// 多声OFF時 (およびPicoDVIビルドのDVIモード中) はゲートで何もせず即帰る
static alarm_pool_t *psg_pool = NULL;//core1専用のアラームプール (デフォルトプール (core0) とは別)
static repeating_timer_t psg_emu_timer;
static bool psg_emu_timer_started = false;//core1再起動時の二重登録防止

//音声アラームの実動作カウンタ (HDMI/NTSCの切り分け用)
static volatile uint32_t psg_alarm_count_core1 = 0;
static volatile int8_t psg_last_mixed = 0;
static volatile int psg_last_level = 0;
static uint32_t psg_diag_last_ms = 0;
static int psg_last_tone_freq = 0;
static uint32_t psg_last_tone_wrap = 0;
static float psg_last_tone_clkdiv = 1.0f;

//MML開始時点のノート値 (NTSC/HDMIで同じMMLの音程を比較するため)
static const char *psg_log_mml[3];
static uint32_t psg_log_play_id = 0;
static uint8_t psg_log_note_seen[3];
static int psg_log_note_tone[3];
static int psg_log_note_freq[3];
static uint16_t psg_log_note_period[3];

void psg_diag_play_start(const char* m0, const char* m1, const char* m2);
void psg_diag_note(int ch, int tone, uint16_t period);
void psg_diag_beep(int tone, int len);

//PSGの1ステップ分の合成とPWM出力
static inline void psg_output_mixed() {
    int8_t mixed = psg_emu_tick(); // -45..+45 (3ch × 音量±15、双極性混合)
    //3声同時は ±45 × 16 が上下限に張り付いてクリップするため、3声時だけゲインを落とす
    int active = 0;
    for (int i = 0; i < 3; i++) {
        if (psg_ch_period[i] && (psg_regs[8 + i] & 0x0F) && !((psg_regs[7] >> i) & 1)) active++;
    }
    int gain = (active >= 3) ? 11 : 16;
    int level = 512 + mixed * gain;
    if (level < 0)
        level = 0;
    if (level > SOUND_PWM_WRAP)
        level = SOUND_PWM_WRAP;
    psg_last_mixed = mixed;
    psg_last_level = level;
    pwm_set_gpio_level(SOUND_PIN, level);
}

//core1専用プールの18µs音声タイマー (DVI/NTSC共通)。
//HSTX (0x40) がPSGより先に処理されるため、表示を犠牲にせず音声を動かせる
static bool __not_in_flash_func(psg_emu_timer_callback)(repeating_timer_t* rt) {
    psg_alarm_count_core1++;
    if (!psg_audio_gate || !sound_multi_mode) return true;
    psg_output_mixed();
    return true;
}

// core1のエントリから呼ぶ: core1専用のアラームプールと常駐18µsタイマーを設定する
void psg_audio_core1_setup() {
    dbg_str("[C1] audio setup (pool)\r\n");
    if (!psg_pool) {
        psg_pool = alarm_pool_create_with_unused_hardware_alarm(1);
        if (!psg_pool) {
            dbg_str("[C1] alarm pool create FAIL\r\n");
            return;
        }
        //PSGはHSTX (0x40) より下位にして表示を優先する
        irq_set_priority(TIMER_ALARM_IRQ_NUM(PICO_DEFAULT_TIMER_INSTANCE(), alarm_pool_hardware_alarm_num(psg_pool)), 0x80);
    }
    if (!psg_emu_timer_started) {
        alarm_pool_add_repeating_timer_us(psg_pool, -PSG_EMU_TIMER_US,
            psg_emu_timer_callback, NULL, &psg_emu_timer);
        psg_emu_timer_started = true;
    }
}

//PLAY開始時にMML文字列を記録する (最初のノート値はpsg_diag_noteで記録)
void psg_diag_play_start(const char* m0, const char* m1, const char* m2) {
    psg_log_play_id++;
    psg_log_mml[0] = m0;
    psg_log_mml[1] = m1;
    psg_log_mml[2] = m2;
    psg_log_note_seen[0] = psg_log_note_seen[1] = psg_log_note_seen[2] = 0;
    char dbg[160];
    snprintf(dbg, sizeof dbg, "PLAY#%lu m0=%s m1=%s m2=%s\n",
             (unsigned long)psg_log_play_id,
             m0 ? m0 : "-", m1 ? m1 : "-", m2 ? m2 : "-");
    dbg_str(dbg);
}

//最初に解析された各chのノート値を記録する
void psg_diag_note(int ch, int tone, uint16_t period) {
    if (ch < 0 || ch > 2 || psg_log_note_seen[ch]) return;
    psg_log_note_seen[ch] = 1;
    psg_log_note_tone[ch] = tone;
    psg_log_note_freq[ch] = tone ? 60 * 261 / 2 / tone : 0;
    psg_log_note_period[ch] = period;
}

void psg_diag_beep(int tone, int len) {
    int freq = 60 * 261 / 2 / tone;
    int wrap = (int)(sound_tone_counter_hz() / (uint32_t)freq) - 1;
    char dbg[96];
    snprintf(dbg, sizeof dbg, "BEEP tone=%d len=%d f=%d wrap=%d\n",
             tone, len, freq, wrap);
    dbg_str(dbg);
}

//音声の実動作を1秒ごとにUARTへ出力 (OLEDには出さない)。mainループから呼ぶ
void psg_diag_tick() {
    if (!sound_multi_mode && !psg_last_tone_freq) return;
    uint32_t now = to_ms_since_boot(get_absolute_time());
    if (now - psg_diag_last_ms < 1000) return;
    psg_diag_last_ms = now;
    char dbg[256];
    snprintf(dbg, sizeof dbg, "PSG m=%d gate=%d a1=%lu period=%u/%u/%u mixed=%d level=%d f=%d wrap=%lu div=%.2f play#%lu n0=%d/%d/%u n1=%d/%d/%u n2=%d/%d/%u\n",
             (int)video_output_mode, (int)psg_audio_gate,
             (unsigned long)psg_alarm_count_core1,
             (unsigned)psg_ch_period[0], (unsigned)psg_ch_period[1], (unsigned)psg_ch_period[2],
             (int)psg_last_mixed, (int)psg_last_level,
             psg_last_tone_freq, (unsigned long)psg_last_tone_wrap, psg_last_tone_clkdiv,
             (unsigned long)psg_log_play_id,
             psg_log_note_tone[0], psg_log_note_freq[0], (unsigned)psg_log_note_period[0],
             psg_log_note_tone[1], psg_log_note_freq[1], (unsigned)psg_log_note_period[1],
             psg_log_note_tone[2], psg_log_note_freq[2], (unsigned)psg_log_note_period[2]);
    dbg_str(dbg);
}

//SLEEP復帰後に呼ぶ: 音声タイマーを現在時刻から張り直す
void psg_audio_timer_reset() {
    if (psg_emu_timer_started) {
        cancel_repeating_timer(&psg_emu_timer);
        psg_emu_timer_started = false;
        psg_audio_core1_setup();
    }
}

//HSTX自己修復 (core1再起動) の前に呼ぶ。
//core1専用プールはリセット後も再利用するため、ここでは破棄しない
//(psg_emu_timer_startedはtrueのまま保持し、再登録による二重登録を防ぐ)
void psg_audio_core1_teardown() {
}

void sound_init() {
    _g.psgratio = 1;
    gpio_set_function(SOUND_PIN, GPIO_FUNC_PWM);
    // 音声出力パッドを最大駆動(12mA)+高速スルーレートに設定する (既定は4mA)
    gpio_set_drive_strength(SOUND_PIN, GPIO_DRIVE_STRENGTH_12MA);
    gpio_set_slew_rate(SOUND_PIN, GPIO_SLEW_RATE_FAST);
    slice_num = pwm_gpio_to_slice_num(SOUND_PIN);
    pwm_set_clkdiv(slice_num, sound_tone_clkdiv()); // 1/2MHzカウンタ (PWMトーンモード)
    pwm_set_wrap(slice_num, 0);
    pwm_set_gpio_level(SOUND_PIN, 0);
    pwm_set_enabled(slice_num, true);
    prev_tone = 0;
    psg_emu_init();
    sound_multi_mode = false;
    sound_multi_play = false;
    // NOTE: core1の起動とpsg_audio_core1_setup()の呼び出しはビデオバックエンド側
    // (HSTXビルド: hstx_core1_launch / PicoDVIビルド: core1_psg_dvi_entry) が行う
}

// 多声PSGモード切替 (psg.h / basic.hのSOUNDコマンドから呼ばれる)
// on=true:  PWMをデューティモード (wrap=1023) にしPSGエミュ出力を有効化
// on=false: PWMをトーンモード (1/2MHzカウンタ) に戻す
// 音声タイマーはcore1で常駐しているため、ここのON/OFFはゲート判定とフラグ・PWM設定のみ
// by_play=true: 多声PLAYによるモードON (psg_tickが全声終了を検出して自動OFF)
void sound_set_multi_mode(bool on, bool by_play) {
    if (on && !psg_audio_allowed()) {
        //このモードでは多声PSG不可 (PicoDVIビルドのDVIモード) → PWMトーンモードを維持する
        //(PLAY 2-3声のうちvoice0のみPWMトーンで鳴る。voice1/2は無音)
        on = false;
        sound_multi_play = false;
    }
    if (on) {
        if (!sound_multi_mode) {
            // 先にPWMをデューティモードへ (クロック無分周: キャリア = sysclk/1024)。
            // sound_multi_modeは最後に立てる (core1が未設定のPWMへ書かないように)
            pwm_set_enabled(slice_num, false);
            //多声キャリアをNTSCと同じ約153.8kHzに固定する (従来は1固定で
            //HDMI時に約263.7kHzとなり、音色/音程が違って聞こえていた)
            pwm_set_clkdiv(slice_num, (float)clock_get_hz(clk_sys) / 157500000.0f);
            pwm_set_wrap(slice_num, SOUND_PWM_WRAP);
            pwm_set_counter(slice_num, 0);
            pwm_set_gpio_level(SOUND_PIN, 0);
            pwm_set_enabled(slice_num, true);
            psg_emu_init();
            sound_multi_mode = true;
        }
        if (by_play) {
            sound_multi_play = true;
        }
    } else {
        if (!sound_multi_mode && !sound_multi_play)
            return; // 既にPWMトーンモード
        sound_multi_mode = false; // 先にOFF (core1のPWMデューティ書き込みを止める)
        sound_multi_play = false;
        _g.psgtone = 0; // 停止トーンの残存でPWMが再発音するのを防止
        prev_tone = 0;  // set_tone()に再設定させる
        // PWMをトーンモードへ戻す (1/2MHzカウンタ)
        pwm_set_enabled(slice_num, false);
        pwm_set_clkdiv(slice_num, sound_tone_clkdiv());
        pwm_set_wrap(slice_num, 0);
        pwm_set_counter(slice_num, 0);
        pwm_set_gpio_level(SOUND_PIN, 0);
        pwm_set_enabled(slice_num, true);
    }
}

// 60FPSタイマーから呼ばれる: _g.psgtone → PWM周波数設定 (旧IchigoJam_P方式)
// PWMハードウェアが正確な方形波を生成するため、タイマージッタがなくクリアな音が出る
// 多声モード中は音声ISRがPWMデューティを制御するため何もしない
void set_tone() {
    if (sound_multi_mode) {
        return;
    }
    if (prev_tone != _g.psgtone) {
        if (_g.psgtone) {
            int freq = 60 * 261 / 2 / _g.psgtone;
            int wrap = (int)(sound_tone_counter_hz() / (uint32_t)freq) - 1;
            psg_last_tone_freq = freq;
            psg_last_tone_wrap = wrap;
            psg_last_tone_clkdiv = sound_tone_clkdiv();
            if (wrap < 0) {
                wrap = 0;
            } else if (wrap > 0xffff) {
                wrap = 0xffff;
            }
            pwm_set_wrap(slice_num, wrap);
            pwm_set_gpio_level(SOUND_PIN, wrap / 2); // 50%デューティ = 方形波
        } else {
            pwm_set_counter(slice_num, 0);
            pwm_set_gpio_level(SOUND_PIN, 0); // 消音
        }
    }
    prev_tone = _g.psgtone;
}

//クロックを変更したときにPWMの分周比を再設定する
void sound_reconfig() {
    // スリープ復帰/クロック変更後に音声出力パッド設定を再適用
    gpio_set_drive_strength(SOUND_PIN, GPIO_DRIVE_STRENGTH_12MA);
    gpio_set_slew_rate(SOUND_PIN, GPIO_SLEW_RATE_FAST);
    if (sound_multi_mode) {
        //多声キャリアはモードによらず一定 (約153.8kHz) にする
        pwm_set_clkdiv(slice_num, (float)clock_get_hz(clk_sys) / 157500000.0f);
    } else {
        pwm_set_clkdiv(slice_num, sound_tone_clkdiv());
        prev_tone = 0; //次のset_toneで再設定させる
    }
}

static void sound_switch(int on) {
    if (sound_multi_mode) {
        return; // 多声モード中は音声ISRが制御 (PWMトーンの開始/停止はしない)
    }
    if (on) {
        // set_tone()がPWM周波数を設定する (ここではPWMを有効化のみ)
    } else {
        pwm_set_counter(slice_num, 0);
        pwm_set_gpio_level(SOUND_PIN, 0); // 消音
    }
}

#endif
