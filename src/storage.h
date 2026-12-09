//picoに焼いたプログラムはフラッシュメモリの先頭に配置される
//プログラム領域の終わりは、build/milkjam.elf.mapのflash_binary_endの下7桁を見ればわかるが、かなり余裕がある
//IchigoJamのプログラムはフラッシュメモリの後ろの方に保存する
//Pico 2 Wのフラッシュ容量=4MB (PICO_FLASH_SIZE_BYTES)。1ブロックの容量=0x10000, FLASH_SECTOR_SIZE=0x1000(単位はバイト)
#ifndef __STORAGE_H__
#define __STORAGE_H__
#include "all_includes.h"
#include "pico/flash.h"

#define FLASH_IJ_OFFSET (PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE * 2)//SAVE0,LOAD0で操作するセクタの先頭(一番最後のセクタはKBDの設定値などを保存するのに使うので、その1つ前のセクタ)
#define EEPROM_OFFSET 100
//4K版: 外部EEPROMのスロット数 (1スロット=4096バイト、32スロット=128KB、表示/保存範囲は100..131固定)
#define EEPROM_SIZE 32
#define SIZELIMIT (IJB_SIZEOF_LIST - 2)//=1プログラムのサイズ (4K版: 4096)

INLINE int IJB_file() {
    return _g.lastfile;
}

uint32_t calc_flash_offset(int n) {
    return FLASH_IJ_OFFSET - n * FLASH_SECTOR_SIZE;
}

uint32_t get_config_offset() {
    return calc_flash_offset(-1);//一番最後のセクタ
}

uint8_t* get_flash(uint32_t offset) {
    return (uint8_t*)(XIP_BASE + offset);
}

//NTSC中はcore1へフラッシュ操作を委譲し、core0のDMA割込みを継続する。
//実体はsound.h (include順の関係で前方宣言)。
static int __not_in_flash_func(flash_core1_op_and_wait)(uint32_t offset, const uint8_t* data);

//core1のPSG/映像処理がXIP停止中にフラッシュを読まないよう、SDKのロックアウト付き
//安全区間で消去・書込する。データはROMが要求する4バイトアライメントを保証する。
static uint8_t flash_sector_write_buffer[FLASH_SECTOR_SIZE] __attribute__((aligned(4)));
typedef struct {
    uint32_t offset;
    const uint8_t* data;
} flash_sector_write_params;

static void __attribute__((noinline)) __not_in_flash_func(flash_sector_write_proc)(void* param) {
    const flash_sector_write_params* p = (const flash_sector_write_params*)param;
    flash_range_erase(p->offset, FLASH_SECTOR_SIZE);
    flash_range_program(p->offset, p->data, FLASH_SECTOR_SIZE);
}

//戻り値: 0=成功、1=安全区間の確保/復帰失敗
static int flash_write_sector_safe(uint32_t offset, const uint8_t* data) {
    memcpy(flash_sector_write_buffer, data, FLASH_SECTOR_SIZE);
    if (ntsc_active()) {
        return flash_core1_op_and_wait(offset, flash_sector_write_buffer);
    }
    flash_sector_write_params params = { offset, flash_sector_write_buffer };
    int rc = flash_safe_execute(flash_sector_write_proc, &params, 2000);
    return rc == PICO_OK ? 0 : 1;
}

// err:1 no_err:0
static int IJB_save(int n, uint8* list, int size) {
    _g.lastfile = n;
    int res;
    if (0 <= n && n < N_FLASH_STORAGE) {
        uint32_t offset = calc_flash_offset(n);
        if (ntsc_active()) {
            //DVIと同様、書込み中は一旦停止してDMA/PWM状態を完全にリセットする
            bool active = video_active();
            video_off(0);
            res = flash_write_sector_safe(offset, list);
            if (active) video_on();
        } else {
            //DVIモードは書込中に映像を維持できないため、停止/再開する (停止状態だったら再開しない)
            bool active = video_active();
            video_off(0);
            int save = save_and_disable_interrupts();
            res = flash_write_sector_safe(offset, list);
            //フラッシュ書込後はDMA完了割込みが再開しないことがあるため次回開始時にDMAブロックをリセットする
            hstx_block_reset_pending = true;
            if (active) {
                video_on();
            }
            restore_interrupts(save);
        }
    } else if (EEPROM_OFFSET <= n && n < EEPROM_OFFSET + EEPROM_SIZE) {
        res = write_eeprom((n - EEPROM_OFFSET) * SIZELIMIT, list, SIZELIMIT);
    } else {
        res = 1;
    }
    return res;
}

// ret:size if:-1 err
static int IJB_load(int n, uint8* list, int sizelimit, int init) {
    if (init) {
        _g.lastfile = n;
    }
    if (0 <= n && n < N_FLASH_STORAGE) {
        const uint8_t* flash = get_flash(calc_flash_offset(n));
        //TODO IchigoJam以外で使ったことのあるpicoでは正しく判定できないので、別の方法を考える
        if (*(int16*)flash == -1) {//未使用領域の初期値
            *(uint16*)list = 0;
            return -1;
        }
        memcpy(list, flash, sizelimit);
        return sizelimit;
    } else if (EEPROM_OFFSET <= n && n < EEPROM_OFFSET + EEPROM_SIZE) {
        return read_eeprom((n - EEPROM_OFFSET) * SIZELIMIT, list, sizelimit);
    } else {
        return -1;
    }
}

#endif