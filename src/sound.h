#ifndef __SOUND_H__
#define __SOUND_H__
#include "all_includes.h"
#include "hardware/timer.h"
#include "hardware/uart.h"
#include "hardware/structs/watchdog.h"
#include "hardware/structs/systick.h"

#define SOUND_PIN 20

//UARTへのHSTX/PSGデバッグ出力は使用しない
#define MILKJAM_HSTX_DBG 0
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

// ===== NTSC中のフラッシュ書込み (core1委譲) =====
//core0はDMA_IRQ_1だけを有効にしてRAM内で完了を待ち、NTSC合成を継続する。
//core1側はPSG等の割込みを止め、消去・書込をRAMから実行する。
static volatile uint32_t flash_core1_offset = 0;
static volatile const uint8_t* flash_core1_data = NULL;
static volatile uint8_t flash_core1_request = 0;
static volatile uint8_t flash_core1_done = 0;
static volatile uint8_t flash_core1_abort = 0;

static void __attribute__((noinline)) __not_in_flash_func(core1_watchdog_feed)(void) {
    watchdog_hw->load = WATCHDOG_TIMEOUT_MS * 2000;
}

static void __attribute__((noinline)) __not_in_flash_func(core1_flash_wait_ready)(void) {
    uint8_t tx[2] = { 0x05, 0x00 };
    uint8_t rx[2];
    uint32_t guard = 0;
    do {
        core1_watchdog_feed();
        flash_do_cmd(tx, rx, 2);
        if (++guard > 1000000u) {
            flash_core1_abort = 1;
            break;
        }
    } while (rx[1] & 0x01);
}

static void __attribute__((noinline)) __not_in_flash_func(core1_flash_program_sector)(uint32_t offset, const uint8_t* data) {
    uint8_t we[1] = { 0x06 };
    uint8_t dummy[1];
    uint8_t tx[4 + 256];
    uint8_t rx[4 + 256];
    for (int page = 0; page < FLASH_SECTOR_SIZE / 256; page++) {
        if (flash_core1_abort) break;
        uint32_t addr = offset + (uint32_t)page * 256;
        tx[0] = 0x02;
        tx[1] = (uint8_t)(addr >> 16);
        tx[2] = (uint8_t)(addr >> 8);
        tx[3] = (uint8_t)addr;
        for (int i = 0; i < 256; i++) tx[4 + i] = data[page * 256 + i];
        flash_do_cmd(we, dummy, 1);
        flash_do_cmd(tx, rx, sizeof(tx));
        core1_flash_wait_ready();
    }
}

//core1の待機ループから呼ぶ。要求がないときは即復帰する。
static void __attribute__((noinline)) __not_in_flash_func(core1_flash_poll)(void) {
    if (!flash_core1_request) return;
    flash_core1_request = 0;
    __dmb();
    uint32_t save = save_and_disable_interrupts();
    flash_range_erase(flash_core1_offset, FLASH_SECTOR_SIZE);
    core1_flash_program_sector(flash_core1_offset, (const uint8_t*)flash_core1_data);
    restore_interrupts(save);
    flash_core1_done = 1;
    __dmb();
}

//core0をRAMで待機させるため、呼出しから復帰までXIPを参照しない。
//Milkjamでは消去中のNTSC割込み継続を断念し、core0は全割込みを停止して待機する。
//完了後に呼出し側がDMAを再構成するため、保存中の短い映像停止で永久停止を防ぐ。
static int __attribute__((noinline)) __not_in_flash_func(flash_core1_op_and_wait)(uint32_t offset, const uint8_t* data) {
    uint32_t interrupt_state = save_and_disable_interrupts();
    flash_core1_offset = offset;
    flash_core1_data = data;
    flash_core1_done = 0;
    flash_core1_abort = 0;
    __dmb();

#if PICO_RP2350
    uint32_t nvic_state[(NUM_IRQS + 31) / 32];
    for (uint i = 0; i < (NUM_IRQS + 31) / 32; i++) {
        nvic_state[i] = nvic_hw->iser[i];
        nvic_hw->icer[i] = 0xFFFFFFFFu;
    }
#else
    uint32_t nvic_state = nvic_hw->iser;
    nvic_hw->icer = 0xFFFFFFFFu;
#endif
    uint32_t systick_ctrl = systick_hw->csr;
    systick_hw->csr = systick_ctrl & ~1u;
    hw_clear_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_ENABLE_BITS);

    //割込み構成を整えてから要求するため、core0がXIPへ戻ることはない。
    flash_core1_request = 1;
    __dmb();
    __sev();
    while (!flash_core1_done) {
        tight_loop_contents();
    }
    __dmb();

    systick_hw->csr = systick_ctrl;
#if PICO_RP2350
    for (uint i = 0; i < (NUM_IRQS + 31) / 32; i++) {
        nvic_hw->iser[i] = nvic_state[i];
    }
#else
    nvic_hw->iser = nvic_state;
#endif
    watchdog_hw->load = WATCHDOG_TIMEOUT_MS * 2000;
    hw_set_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_ENABLE_BITS);
    restore_interrupts(interrupt_state);
    return flash_core1_abort ? 1 : 0;
}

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
    pwm_set_gpio_level(SOUND_PIN, level);
}

//core1専用プールの18µs音声タイマー (DVI/NTSC共通)。
//HSTX (0x40) がPSGより先に処理されるため、表示を犠牲にせず音声を動かせる
static bool __not_in_flash_func(psg_emu_timer_callback)(repeating_timer_t* rt) {
    if (!psg_audio_gate || !sound_multi_mode) return true;
    psg_output_mixed();
    return true;
}

// core1のエントリから呼ぶ: core1専用のアラームプールと常駐18µsタイマーを設定する
void psg_audio_core1_setup() {
    if (!psg_pool) {
        psg_pool = alarm_pool_create_with_unused_hardware_alarm(1);
        if (!psg_pool) {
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
