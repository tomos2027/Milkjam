//picoに焼いたプログラムはフラッシュメモリの先頭に配置される
//プログラム領域の終わりは、build/milkjam.elf.mapのflash_binary_endの下7桁を見ればわかるが、かなり余裕がある
//IchigoJamのプログラムはフラッシュメモリの後ろの方に保存する
//Pico 2 Wのフラッシュ容量=4MB (PICO_FLASH_SIZE_BYTES)。1ブロックの容量=0x10000, FLASH_SECTOR_SIZE=0x1000(単位はバイト)
#ifndef __STORAGE_H__
#define __STORAGE_H__
#include "all_includes.h"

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

// err:1 no_err:0
static int IJB_save(int n, uint8* list, int size) {
    _g.lastfile = n;
    int res;
    if (0 <= n && n < N_FLASH_STORAGE) {
        uint32_t offset = calc_flash_offset(n);
        if (ntsc_active()) {
            //NTSC動作中は映像を止めずに書き込む (save_video_mode_configと同じ方式:
            //DMAチェーンはSRAMだけで動くため割り込み禁止中も同期信号は保たれ、画面は書込中一時フリーズするだけ)
            int save = save_and_disable_interrupts();
            flash_range_erase(offset, FLASH_SECTOR_SIZE);
            flash_range_program(offset, list, FLASH_SECTOR_SIZE);
            restore_interrupts(save);
            //長い割り込み禁止で走査線カウンタが表示位置からずれたので、位相を合わせ直す
            ntsc_release();
            ntsc_init();
        } else {
            //DVIモードは書込中に映像を維持できないため、停止/再開する (停止状態だったら再開しない)
            bool active = video_active();
            video_off(0);
            int save = save_and_disable_interrupts();
            flash_range_erase(offset, FLASH_SECTOR_SIZE);
            flash_range_program(offset, list, FLASH_SECTOR_SIZE);
            //フラッシュ書込後はDMA完了割込みが再開しないことがあるため次回開始時にDMAブロックをリセットする
            hstx_block_reset_pending = true;
            if (active) {
                video_on();
            }
            restore_interrupts(save);
        }
        res = 0;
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