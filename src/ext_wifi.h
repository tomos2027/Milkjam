//IchigoJam PW: WiFi接続管理 (Pico W内蔵CYW43 + lwIP)
//ichigojam_iotpad_no15e のWiFi機能をPico W内部に移植したもの (IOTPAD機能の一部)
//EJコマンド (ext_iotpad.h) から使用する。既存ファイルへの影響は
//init.hのiotpad_wifi_bootinit()/iotpad_wifi_tick()呼び出しのみ
#ifndef __EXT_WIFI_H__
#define __EXT_WIFI_H__
#include "all_includes.h"

#include "pico/cyw43_arch.h"
#include "pico/cyw43_driver.h"
#include "cyw43.h"
#include "hardware/pio.h"
#include "lwip/ip_addr.h"
#include "lwip/netif.h"
#include "lwip/apps/sntp.h"

void iotpad_dbg_str(const char* s); //init.hで定義 (UART診断出力、ext_wifi.hより後ろでincludeされるため前方宣言)
void iotpad_ds18b20_load_flag(); //iotpad_sensors.hで定義 (ext_wifi.hより後ろでincludeされるため前方宣言)
void iotpad_oled_load_font(int idx); //iotpad_oled.hで定義 (ext_wifi.hより後ろでincludeされるため前方宣言)
void iotpad_tb_load_auto(uint16_t v); //iotpad_tb.hで定義 (ext_wifi.hより後ろでincludeされるため前方宣言)
void iotpad_sensors_load_offsets(const uint8_t* cfg); //iotpad_sensors.hで定義 (オフセット5種の起動復元)
void iotpad_web_ap_start(); //ext_web.hで定義 (Web表示モード用のAP+Webサーバー起動、SWITCH 3の実装)
void iotpad_web_ap_stop(); //ext_web.hで定義 (AP+Webサーバー停止、SWITCH 0-2への切替時)
void iotpad_web_ap_default_ssid(char* buf, int len); //ext_web.hで定義 (既定SSID "Milkjam-xxxx")

//設定保存 (flash設定セクタ内レイアウト: [0]=KBD [1]=ビデオモード、[2]以降をIOTPAD用に使用)
#define PW_CFG_SSID_OFF    2
#define PW_CFG_SSID_LEN    32
#define PW_CFG_PASS_OFF    34
#define PW_CFG_PASS_LEN    64
#define PW_CFG_TOKEN_OFF   98
#define PW_CFG_TOKEN_LEN   64
#define PW_CFG_RECON_OFF   162 // 自動再接続間隔(分) 1byte
#define PW_CFG_DS18B20_OFF 163 // DS18B20有効フラグ (0=OFF 1=ON) 1byte
#define PW_CFG_FONT_OFF    164 // OLEDフォント番号 0-4 1byte
#define PW_CFG_TB_AUTO_OFF 165 // ThingsBoard自動送信間隔(秒) 2byte LE (0=OFF)
#define PW_CFG_OFFS_OFF    167 // センサーオフセット5種 (temp/hum/pres/ext1/ext2) 各float 4byte LE 計20byte
#define PW_CFG_APSSID_OFF  189 // Web表示モード (SWITCH 3) 用AP SSID 32byte (未設定=既定"Milkjam-xxxx")
#define PW_CFG_APPASS_OFF  221 // Web表示モード用APパスワード 64byte (未設定=既定"12345678")
#define WEB_AP_DEFAULT_PASS "12345678" // Web表示モードの既定APパスワード (ext_web.hも参照)

#define PW_WIFI_CONNECT_TIMEOUT_MS 15000 // EJ "APC"の接続待ち (DHCP含めて余裕を持たせる)
#define PW_WIFI_STABLE_MS         3000   // 接続後にNTP同期を開始するまでの安定待ち (pad準拠)
#define PW_NTP_WAIT_MS            5000   // EJ "SYNCTIME"のNTP待ち (pad準拠)

static char iotpad_ssid[PW_CFG_SSID_LEN + 1];
static char iotpad_pass[PW_CFG_PASS_LEN + 1];
static char iotpad_token[PW_CFG_TOKEN_LEN + 1];
//Web表示モード (SWITCH 3) 用AP設定 (ext_web.hのAP制御が使用、EJ "SETAPSSID"/"SETAPPASS"で変更)
static char iotpad_ap_ssid[PW_CFG_SSID_LEN + 1];
static char iotpad_ap_pass[PW_CFG_PASS_LEN + 1];
static bool iotpad_ap_active;      // AP動作中 (true=AP配信中、STAは切断されている)
static int  iotpad_reconnect_min;   // 自動再接続間隔(分、0=OFF)
static bool iotpad_wifi_started;   // cyw43_arch_init済み
static bool iotpad_wifi_want;      // 接続を維持すべきか (SSID保存済み or 手動APC)
static uint32_t iotpad_wifi_connect_ms; // 最終接続開始時刻(起動ms)
static bool iotpad_ntp_done;        // 今回の接続でNTP同期を開始済み
static volatile bool iotpad_sntp_synced; // SNTP受信済み (lwIP IRQが書くためvolatile)
void iotpad_cyw43_reapply_clock();//sysクロック変更後のCYW43 PIO SPI分周比再調整 (後で定義)
static bool iotpad_sntp_started;    // sntp_init実行済み (2重init防止)
static uint64_t iotpad_sntp_us_base; // SNTP受信時の起動クロック(µs)
static uint32_t iotpad_sntp_sec_base; // SNTP受信時のUNIX秒(UTC)

//基板LED (GP2: io.hのLED) の制御 — 診断表示用
//Pico WではGP25(Pico無印の基板LED)がWiFi SPIバス専用のため使用禁止、代わりにIchigoJam互換基板のLED(GP2)を使う
static bool iotpad_led_state;
void iotpad_led_set(int on) {
    gpio_init(LED);
    gpio_set_dir(LED, GPIO_OUT);
    gpio_put(LED, on);
    iotpad_led_state = on;
}
void iotpad_led_toggle() {
    iotpad_led_set(!iotpad_led_state);
}

//WiFi状態をPico Wモジュールの内蔵LED (CYW43 WL_GPIO0) に表示: 接続済み=点灯
//WS.LED 0で内蔵LEDを制御中 (ws_builtin_led_override) は書換を抑止する
static bool iotpad_wl_led_on;
static void iotpad_wifi_update_status_led(bool connected) {
    if (!iotpad_wifi_started || connected == iotpad_wl_led_on) return;
    if (ws_builtin_led_override) return;//WS.LED 0が内蔵LEDを占有中
    iotpad_wl_led_on = connected;
    cyw43_arch_lwip_begin();
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, connected);
    cyw43_arch_lwip_end();
}

//PICO2内蔵LED (CYW43 WL_GPIO0) のハートビート/診断表示用
//CYW43操作 (cyw43_arch_gpio_put) は割り込みコンテキストから呼べない (デッドロック/未定義動作) ため、
//iotpad_wl_led_set()/iotpad_wl_led_toggle()は割り込み (timer()) からも呼べるよう
//希望状態の記録のみを行い、実際のGPIO操作はメインスレッドのiotpad_wl_led_apply()で行う
static volatile bool iotpad_wl_led_target;//希望状態 (割り込みからも書くためvolatile)
static volatile bool iotpad_wl_led_dirty;//未反映の希望状態あり
void iotpad_wl_led_set(bool on) {
    if (iotpad_wl_led_target != on) {
        iotpad_wl_led_target = on;
        iotpad_wl_led_dirty = true;
    }
}
void iotpad_wl_led_toggle() {
    iotpad_wl_led_set(!iotpad_wl_led_target);
}
//内蔵LEDへ希望状態を反映 (メインスレッド限定! main()ループとheartbeat_boot_sequence()から呼ぶ)
//iotpad_wifi_bootinit()の後 (cyw43_arch_init成功後) でないと操作不可
//ハートビートが内蔵LEDを専有するため、WiFi状態LEDやWS.LED 0による上書きを抑止する
void iotpad_wl_led_apply() {
    if (!iotpad_wl_led_dirty) return;
    iotpad_wl_led_dirty = false;
    if (!iotpad_wifi_started) return;
    ws_builtin_led_override = true;
    if (iotpad_wl_led_on != iotpad_wl_led_target) {
        iotpad_wl_led_on = iotpad_wl_led_target;
        cyw43_arch_lwip_begin();
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, iotpad_wl_led_on);
        cyw43_arch_lwip_end();
    }
}

//NTP同期済みのUNIXミリ秒 (未同期=0) — ThingsBoard送信のtsに使用
//※uint64必須: UNIX秒×1000はuint32を溢れる (1,791,000,000×1000が折り返して1970年表示になる実測バグ)
static uint64_t iotpad_get_unix_ms() {
    if (!iotpad_sntp_synced) return 0;
    return (uint64_t)iotpad_sntp_sec_base * 1000ULL + (time_us_64() - iotpad_sntp_us_base) / 1000;
}
static uint32_t iotpad_get_unix_sec() {
    if (!iotpad_sntp_synced) return 0;
    return iotpad_sntp_sec_base + (uint32_t)((time_us_64() - iotpad_sntp_us_base) / 1000000);
}

//UNIX秒→年月日時分秒 (Howard Hinnantのcivil_from_days)
static void iotpad_unix_to_ymd(uint32_t sec, uint16_t* y, uint8_t* mo, uint8_t* d, uint8_t* h, uint8_t* mi, uint8_t* s) {
    uint32_t days = sec / 86400;
    uint32_t t = sec % 86400;
    days += 719468;
    uint32_t era = days / 146097;
    uint32_t doe = days - era * 146097;
    uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    uint32_t yy = yoe + era * 400;
    uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    uint32_t mp = (5 * doy + 2) / 153;
    *d = (uint8_t)(doy - (153 * mp + 2) / 5 + 1);
    *mo = (uint8_t)(mp < 10 ? mp + 3 : mp - 9);
    *y = (uint16_t)(yy + (*mo <= 2));
    *h = (uint8_t)(t / 3600);
    *mi = (uint8_t)((t / 60) % 60);
    *s = (uint8_t)(t % 60);
}
//年月日時分秒→UNIX秒 (Howard Hinnantのdays_from_civil)
static uint32_t iotpad_ymd_to_unix(uint16_t y, uint8_t mo, uint8_t d, uint8_t h, uint8_t mi, uint8_t s) {
    y -= (mo <= 2);
    uint32_t era = y / 400;
    uint32_t yoe = y - era * 400;
    //3月=0起点への変換 (mo-3は負になり得るためuint8_t cast禁止 — int算術で計算する)
    uint32_t m0 = (mo > 2) ? (uint32_t)mo - 3 : (uint32_t)mo + 9;
    uint32_t doy = (153 * m0 + 2) / 5 + d - 1;
    uint32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    int32_t days = (int32_t)(era * 146097 + doe) - 719468;
    return (uint32_t)days * 86400 + h * 3600 + mi * 60 + s;
}

//SNTP受信時にlwIPから呼ばれる (lwipopts.hのSNTP_SET_SYSTEM_TIME、lwIP IRQコンテキストで動作)
void iotpad_sntp_set_time(uint32_t sec) {
    iotpad_sntp_synced = true;
    iotpad_sntp_us_base = time_us_64();
    iotpad_sntp_sec_base = sec;
    iotpad_dbg_str("PW: NTP recv\n");//診断: NTP応答の受信を確認 (UARTポーリング書きなのでIRQ内でも安全)
}

//接続済みか (IPアドレス取得済みで判定)
static bool iotpad_wifi_is_connected() {
    if (!iotpad_wifi_started) return false;
    struct netif* n = netif_default;
    return n && netif_is_up(n) && !ip4_addr_isany(netif_ip4_addr(n));
}

//WiFiリンク状態 (CYW43_LINK_*: 0=DOWN 1=JOIN 2=NOIP 3=UP / -1=FAIL -2=NONET -3=BADAUTH)
static int iotpad_wifi_link_status() {
    if (!iotpad_wifi_started) return -100;
    return cyw43_wifi_link_status(&cyw43_state, CYW43_ITF_STA);
}

//IPアドレスの文字列表現
static void iotpad_wifi_get_ip(char* buf, int len) {
    if (iotpad_wifi_is_connected()) {
        snprintf(buf, len, "%s", ip4addr_ntoa(netif_ip4_addr(netif_default)));
    } else {
        snprintf(buf, len, "0.0.0.0");
    }
}

//flash設定セクタの部分更新 (読み出し→変更→消去/書込)
//NTSC稼働中は画面を止めずに書き込む (IJB_saveと同じ方式)
static void iotpad_save_config(const void* data, int offset, int len) {
    uint32_t off = get_config_offset();
    memcpy(tflash, get_flash(off), FLASH_SECTOR_SIZE);
    if (data) {
        memcpy(tflash + offset, data, len);
    }
    if (ntsc_active()) {
        int save = save_and_disable_interrupts();
        flash_range_erase(off, FLASH_SECTOR_SIZE);
        flash_range_program(off, tflash, FLASH_SECTOR_SIZE);
        restore_interrupts(save);
        ntsc_release();
        ntsc_init();
    } else {
        bool active = video_active();
        video_off(0);
        int save = save_and_disable_interrupts();
        flash_range_erase(off, FLASH_SECTOR_SIZE);
        flash_range_program(off, tflash, FLASH_SECTOR_SIZE);
        //フラッシュ書込後はDMA完了割込みが再開しないことがあるため次回開始時にDMAブロックをリセットする
        hstx_block_reset_pending = true;
        if (active) {
            video_on();
        }
        restore_interrupts(save);
    }
}

//設定の読み込み (flash→RAM、起動時に呼ぶ)
static void iotpad_load_settings() {
    const uint8_t* cfg = get_flash(get_config_offset());
    memcpy(iotpad_ssid, cfg + PW_CFG_SSID_OFF, PW_CFG_SSID_LEN);
    iotpad_ssid[PW_CFG_SSID_LEN] = 0;
    memcpy(iotpad_pass, cfg + PW_CFG_PASS_OFF, PW_CFG_PASS_LEN);
    iotpad_pass[PW_CFG_PASS_LEN] = 0;
    memcpy(iotpad_token, cfg + PW_CFG_TOKEN_OFF, PW_CFG_TOKEN_LEN);
    iotpad_token[PW_CFG_TOKEN_LEN] = 0;
    memcpy(iotpad_ap_ssid, cfg + PW_CFG_APSSID_OFF, PW_CFG_SSID_LEN);
    iotpad_ap_ssid[PW_CFG_SSID_LEN] = 0;
    memcpy(iotpad_ap_pass, cfg + PW_CFG_APPASS_OFF, PW_CFG_PASS_LEN);
    iotpad_ap_pass[PW_CFG_PASS_LEN] = 0;
    iotpad_reconnect_min = cfg[PW_CFG_RECON_OFF];
    //未設定(消去状態=0xFF)を空文字/0として扱う (wifi初期化を実行しないようにする)
    if ((uint8)iotpad_ssid[0] == 0xFF) iotpad_ssid[0] = 0;
    if ((uint8)iotpad_pass[0] == 0xFF) iotpad_pass[0] = 0;
    if ((uint8)iotpad_token[0] == 0xFF) iotpad_token[0] = 0;
    if ((uint8)iotpad_ap_ssid[0] == 0xFF) iotpad_ap_ssid[0] = 0;
    if ((uint8)iotpad_ap_pass[0] == 0xFF) iotpad_ap_pass[0] = 0;
    if ((uint8)iotpad_reconnect_min == 0xFF) iotpad_reconnect_min = 0;
    //DS18B20有効フラグ読み込み (IOTPAD、iotpad_sensors.h)
    iotpad_ds18b20_load_flag();
    //OLEDフォント番号読み込み (IOTPAD、iotpad_oled_h。未設定=0xFFは範囲外なのでiotpad_oled_load_font内で拒否=規定値2=8x13維持)
    iotpad_oled_load_font((int)(uint8)cfg[PW_CFG_FONT_OFF]);
    //ThingsBoard自動送信間隔読み込み (IOTPAD、iotpad_tb.h。未設定=0xFFFFは0=OFFとして扱う)
    uint16_t tb_auto = (uint16_t)(cfg[PW_CFG_TB_AUTO_OFF] | (cfg[PW_CFG_TB_AUTO_OFF + 1] << 8));
    iotpad_tb_load_auto(tb_auto == 0xFFFF ? 0 : tb_auto);
    //センサーオフセット5種読み込み (IOTPAD、iotpad_sensors.h)
    iotpad_sensors_load_offsets(cfg + PW_CFG_OFFS_OFF);
}

//SNTP開始 (NTPサーバはpad準拠)
//※lwIPのsntp_init()は「既に初期化済みなら何もしない」仕様のため、冪等化して2回呼ばない
//  (sntp_stop()はDNS解決保留中のコールバックがNULLのpcbへアクセスする危険があるため使用しない)
//※メインスレッドからlwIP関数を呼ぶためcyw43_arch_lwip_begin/endでロック必須
static void iotpad_sntp_start() {
    if (iotpad_sntp_started) return;//開始済みなら何もしない (sntp_initのno-op仕様対策)
    iotpad_sntp_started = true;
    cyw43_arch_lwip_begin();
    sntp_setoperatingmode(SNTP_OPMODE_POLL);
    sntp_setservername(0, "ntp.nict.jp");
    sntp_setservername(1, "pool.ntp.org");
    sntp_init();
    cyw43_arch_lwip_end();
    iotpad_dbg_str("PW: sntp start\n");//診断
}

//使用時の遅延初期化 (起動時の初期化に失敗していた場合の再試行)
static bool iotpad_wifi_ensure_init() {
#ifdef MILKJAM_NO_WIFI
    return false; //非WiFiボード (pico/pico2): WiFi機能は無効
#endif
    if (iotpad_wifi_started) return true;
    if (cyw43_arch_init()) return false;
    iotpad_wifi_started = true;
    iotpad_wifi_update_status_led(false);
    return true;
}

//非同期接続開始 (結果はtick/APSで確認)
static void iotpad_wifi_join_async() {
#ifdef MILKJAM_NO_WIFI
    return; //非WiFiボード
#endif
    cyw43_arch_enable_sta_mode();
    if (cyw43_arch_wifi_connect_async(iotpad_ssid, iotpad_pass, CYW43_AUTH_WPA2_MIXED_PSK) == 0) {
        iotpad_wifi_connect_ms = to_ms_since_boot(get_absolute_time());
        iotpad_wifi_want = true;
    }
}

//ブロック付き接続 (EJ "APC") — 待機中もNTSC表示・ウォッチドッグは生きている
//待機中のリンク状態をUARTに出力する (診断用: -3=BADAUTH=認証失敗、-2=NONET=SSID未発見等)
static bool iotpad_wifi_connect_blocking(int timeout_ms) {
    if (!iotpad_ssid[0]) return false;
    if (!iotpad_wifi_ensure_init()) return false;
    iotpad_wifi_join_async();
    uint64_t start = time_us_64();
    int last_status = -100;
    uint64_t last_print = 0;
    while (time_us_64() - start < (uint64_t)timeout_ms * 1000) {
        if (iotpad_wifi_is_connected()) break;
        int st = iotpad_wifi_link_status();
        uint64_t now = time_us_64();
        if (st != last_status || now - last_print >= 1000000) {
            last_status = st;
            last_print = now;
            char dbg[40];
            snprintf(dbg, sizeof dbg, "PW: link=%d (%llus)\n", st, (unsigned long long)((now - start) / 1000000));
            iotpad_dbg_str(dbg);
        }
        sleep_ms(100);
    }
    iotpad_dbg_str("PW: link wait end\n");
    return iotpad_wifi_is_connected();
}

static void iotpad_wifi_disconnect() {
#ifdef MILKJAM_NO_WIFI
    return; //非WiFiボード
#endif
    if (iotpad_wifi_started) {
        //sntp_stopはlwIP内部状態を操作するためロック必須
        cyw43_arch_lwip_begin();
        sntp_stop();
        cyw43_arch_lwip_end();
        iotpad_sntp_started = false;//次回接続時にsntp_initをやり直せるようにする
        iotpad_sntp_synced = false;
        cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
        iotpad_wifi_want = false;
        iotpad_ntp_done = false;
    }
}

//起動時: WiFi(CYW43)を常に初期化し、SSID保存済みなら自動接続する
//※ichigojam_init(タイトル+OK表示)の後にmain()から呼ぶ:
//  - コールスタックが浅く安定した環境で初期化するため (BASICコマンド実行中の深いスタックから呼ぶと安定しない)
//  - cyw43_arch_initのファームウェアロード(~440KB、1〜2秒)はNTSC割り込みより優先度が低いため表示は維持される
//  - 失敗時は画面に診断を表示して継続 (BASICはWiFiなしでも動作可、EJ "APC"で再試行)
void iotpad_wifi_bootinit() {
#ifdef MILKJAM_NO_WIFI
    //非WiFiボード (pico/pico2): cyw43_arch_initを呼ばない (WiFiチップなし)。
    //設定 (センサーオフセット等) のflash読み込みはI2Cセンサー用に実施する
    iotpad_dbg_str("\r\nPW: WiFi unavailable on this board\r\n");
    iotpad_load_settings();
    iotpad_wifi_started = false;
    return;
#endif
    iotpad_load_settings();
    iotpad_dbg_str("\r\nPW: cyw43 init...\r\n");//診断: WiFi初期化開始 (UART 115200 GP0)
    if (cyw43_arch_init()) {
        //CYW43初期化失敗 (EJ "APC"時に再試行する)
        iotpad_dbg_str("PW: cyw43 init FAIL\r\n");
        put_str("W:WIFI INIT FAIL\n");
        return;
    }
    iotpad_dbg_str("PW: cyw43 init OK\r\n");
    iotpad_wifi_started = true;
    iotpad_cyw43_reapply_clock();//起動時のクロックをdividerの基準として記録
    iotpad_wifi_update_status_led(false);//未接続=消灯
    if (video_output_mode == VIDEO_MODE_WEB) {
        //Web表示モード (SWITCH 3) で起動: 家のWiFiには繋がずAP+Webサーバーを起動する
        iotpad_web_ap_start();
    } else if (iotpad_ssid[0]) {
        iotpad_wifi_join_async();
    }
}

//sysクロック変更後にCYW43 (WiFi) のPIO SPI分周比を再調整する
//SWITCHコマンドはsysクロックを切替える (NTSC/WEB=157.5MHz、DVI/TFT=270MHz) が、
//CYW43との通信はPIO (固定divider=2) で行われSPI速度がクロックに比例するため、
//270MHzではSPIが規格速度 (約33MHz) を大きく超え、転送エラーとドライバのエラー復旧が
//core0を圧迫してキー入力がもたついていた (SDKのcyw43_driver.hにも「system clockを
//変えた場合はdividerの調整が必要」と記載がある)。起動時のSPI速度を維持するように
//dividerを再計算して適用する (video_switch_modeからクロック変更のたびに呼ぶ)
static uint32_t cyw43_div_clock_hz = 0;//divider=2で動作していた起動時のclk_sys (0=未記録)
void iotpad_cyw43_reapply_clock() {
    if (!iotpad_wifi_started) return;
    uint32_t clk = clock_get_hz(clk_sys);
    if (cyw43_div_clock_hz == 0) {
        cyw43_div_clock_hz = clk;//初回 (cyw43_arch_init直後) は基準を記録するだけ
        return;
    }
    if (clk == cyw43_div_clock_hz) return;
    //divider = 2 × clk / 起動時clk (8.8固定小数点。どのクロックでも
    //SPI速度を起動時 (divider=2のとき) と同一に保つ。
    //※基準は起動時クロックのまま更新しない (更新すると切替を重ねるたびに
    // dividerが累積誤差を起こし、往復後にSPI速度が規格を超える)
    uint32_t d88 = (uint32_t)(((uint64_t)clk * 2 * 256 + cyw43_div_clock_hz / 2) / cyw43_div_clock_hz);
    uint32_t div_int = d88 >> 8;
    uint8_t div_frac8 = (uint8_t)(d88 & 0xFF);
    if (div_int == 0) { div_int = 1; div_frac8 = 0; }
    cyw43_set_pio_clkdiv_int_frac8(div_int, div_frac8);
    //稼働中のSMへも適用する (setterは次回SM初期化時にしか反映されないため):
    //WL_CLOCK (GP29) をサイドセットするSMを探してCLKDIVを書き換える。
    //※cyw43ロックを取得してから適用する (トランザクション中のCLKDIV書き換えと
    // カウンタリスタートはSPIビットストリームを壊しチップのプロトコル状態を
    // 崩すため。ロック中は転送が完了してSMがアイドル状態であることが保証される)
    cyw43_arch_lwip_begin();
    //WL_CLOCK (GP29) が属するPIOインスタンスをGPIO機能から特定する。
    //RP2350にはPIO0/1/2の3つがあり、pio_claim_free_sm_and_add_program_for_gpio_rangeは
    //番号の大きいPIOから割り当てるため、CYW43は通常PIO2を使う。
    //(以前はpio0/pio1しか見ておらず、PIO2のCYW43へdividerが適用されていなかった)
    int pio_num;
    switch (gpio_get_function(CYW43_DEFAULT_PIN_WL_CLOCK)) {
        case GPIO_FUNC_PIO0: pio_num = 0; break;
        case GPIO_FUNC_PIO1: pio_num = 1; break;
#ifdef PICO_RP2350
        case GPIO_FUNC_PIO2: pio_num = 2; break; //RP2350にはPIO2もある (RP2040にはない)
#endif
        default: pio_num = -1; break;
    }
    if (pio_num >= 0) {
        PIO pio = pio_get_instance((uint)pio_num);
        for (uint sm = 0; sm < NUM_PIO_STATE_MACHINES; sm++) {
            //PINCTRLレジスタを直接読み、WL_CLOCK (GP29) をサイドセットするSMを探す
            uint pinctrl = pio->sm[sm].pinctrl;
            if (((pinctrl >> PIO_SM0_PINCTRL_SIDESET_BASE_LSB) & 0x1f) == CYW43_DEFAULT_PIN_WL_CLOCK) {
                pio_sm_set_clkdiv(pio, sm, (float)d88 / 256.0f);
                pio_sm_clkdiv_restart(pio, sm);
                char dbg[48];
                snprintf(dbg, sizeof dbg, "PW: clk=%lu div=%u.%02u pio%d sm%u\n",
                         (unsigned long)clk, (unsigned)div_int, (unsigned)((d88 & 0xFF) * 100 / 256),
                         pio_num, (unsigned)sm);
                iotpad_dbg_str(dbg);
                break;
            }
        }
    }
    cyw43_arch_lwip_end();
}

//WiFi管理の定期処理 (main()のループから呼ぶ — メインスレッド限定!)
//※状態LED(cyw43_arch_gpio_put)や今後のThingsBoard送信はasync contextと同期する処理のため、
//  割り込みコールバック(timer()等)から呼ぶとデッドロック/未定義動作になる
static uint32_t iotpad_wifi_tick_last_ms;
void iotpad_wifi_tick() {
    if (!iotpad_wifi_started) return;
    uint32_t now = to_ms_since_boot(get_absolute_time());
    if (now - iotpad_wifi_tick_last_ms < 10) return; //ループから高頻度で呼ばれるため10msに間引く
    iotpad_wifi_tick_last_ms = now;
    if (iotpad_ap_active) {
        //AP動作中: インターネット経路がないためSTA再接続/NTP開始は行わない (Web画面転送はext_web.hのsys_timeoutで駆動)
        iotpad_wifi_update_status_led(true);//AP配信中=内蔵LED点灯
        return;
    }
    bool connected = iotpad_wifi_is_connected();
    iotpad_wifi_update_status_led(connected);
    if (connected) {
        if (!iotpad_ntp_done && now - iotpad_wifi_connect_ms >= PW_WIFI_STABLE_MS) {
            iotpad_ntp_done = true;
            iotpad_sntp_start(); // 接続安定後にNTP同期開始 (pad準拠)
        }
    } else {
        iotpad_ntp_done = false;
        if (iotpad_wifi_want && iotpad_reconnect_min > 0
            && now - iotpad_wifi_connect_ms > (uint32_t)iotpad_reconnect_min * 60000) {
            iotpad_wifi_join_async(); // 定期再接続 (padのRECONNECT間隔)
        }
    }
}

#endif
