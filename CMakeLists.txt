cmake_minimum_required(VERSION 3.13)

#Milkjam: Raspberry Pi Pico / Pico W / Pico 2 / Pico 2 W (IchigoJam BASICベース)
#※pico_sdk_import.cmakeのinclude時点でSDK初期化(ボード決定)が行われるため、必ずこれより前に置く
#  既定はpico2_w。-DPICO_BOARD=pico|pico_w|pico2|pico2_w でボードを選択する (上書き可能)。
#  非WiFiボード (pico/pico2) ではWiFi機能 (EJ WiFi系/SWITCH 3のブラウザ/WS.LED 0) は無効
if(NOT DEFINED PICO_BOARD)
	set(PICO_BOARD pico2_w CACHE STRING "Board type" FORCE)
endif()
#非WiFiボード (pico/pico2) でもCYW43コード (pico_cyw43_arch) をコンパイルする。
#実行時はMILKJAM_NO_WIFIでcyw43_arch_initを呼ばないためWiFi機能は無効のまま
set(PICO_CYW43_SUPPORTED 1)

# initialize the SDK based on PICO_SDK_PATH
# note: this must happen before project()
include(pico_sdk_import.cmake)
include(pico_extras_import.cmake)

project(milkjam)

# initialize the Raspberry Pi Pico SDK
pico_sdk_init()

# HDMI映像出力バックエンドの選択:
# ON (既定): RP2350のHSTXを直接駆動 (4bppグレースケール、PicoDVI不使用)
# OFF: PicoDVI (PIO) を使うフォールバック (2bpp、RP2040ビルドや動作比較用)
if(NOT DEFINED MILKJAM_USE_HSTX)
	if(PICO_PLATFORM MATCHES "^rp2350")
		set(MILKJAM_USE_HSTX ON)
	else()
		set(MILKJAM_USE_HSTX OFF)
	endif()
endif()
if(MILKJAM_USE_HSTX AND NOT PICO_PLATFORM MATCHES "^rp2350")
	message(FATAL_ERROR "MILKJAM_USE_HSTX=ON requires PICO_PLATFORM=rp2350* (HSTX is RP2350-only)")
endif()
if(MILKJAM_USE_HSTX)
	set(MILKJAM_USE_HSTX_NUM 1)
	message(STATUS "Video backend: RP2350 HSTX (4bpp grayscale)")
else()
	set(MILKJAM_USE_HSTX_NUM 0)
	message(STATUS "Video backend: PicoDVI (PIO, 2bpp)")
endif()

if(NOT MILKJAM_USE_HSTX)
	# DVI映像出力ピン (common_dvi_pin_configs.h):
	# Pico 2 W (RP2350A) はGPIO0-29のみでGP32-39が存在しないため、Pico DVI sock準拠の
	# pico_sock_cfg (TMDS: GP12/18/16 (+1が各々のN)、CLK: GP14/15) を使用する
	set(DVI_DEFAULT_SERIAL_CONFIG "pico_sock_cfg" CACHE STRING
		"Select a default pin configuration from common_dvi_pin_configs.h" FORCE)
	include_directories(
		PicoDVI/software/include
	)
	add_subdirectory(PicoDVI/software/libdvi)
	add_subdirectory(PicoDVI/software/libsprite)
endif()

add_executable(milkjam
	src/main.c
	# NTSC出力は独自実装ライブラリ ntscv (旧KenKenドライバrp2040_pwm_ntsc_textgraphから置換)
	src/video/ntscv_core.c
	src/video/ntscv_palette.c
	src/video/ntscv_render.c
)

target_include_directories(milkjam PUBLIC
	${CMAKE_CURRENT_LIST_DIR}
	# Make sure TinyUSB can find tusb_config.h
	${CMAKE_CURRENT_LIST_DIR}/src
	${CMAKE_CURRENT_LIST_DIR}/src/ntsc
)

# PicoDVI/software/apps/mandelbrot/CMakeLists.txt から引用
target_compile_definitions(milkjam PRIVATE
	MILKJAM_USE_HSTX=${MILKJAM_USE_HSTX_NUM}
)
if(NOT MILKJAM_USE_HSTX)
	target_compile_definitions(milkjam PRIVATE
		DVI_DEFAULT_SERIAL_CONFIG=${DVI_DEFAULT_SERIAL_CONFIG}
		# 文字表示はモノクロ2bpp。TMDSバッファを1レーン分に削減し、全レーンで共有する
		DVI_MONOCHROME_TMDS=1
	)
endif()
# core0スタック予約: RP2350は32KB、RP2040は16KB (複雑な式でスタック溢れしないように、IchigoJam_Pのmemmap拡大と同じ目的)
# (RP2040はSCRATCH_Y 16KBのメモリマップ (memmap_ichigojam_rp2040.ld) を使用するためスタックは16KB)
if(PICO_PLATFORM MATCHES "^rp2350")
	set(MILKJAM_STACK_SIZE 0x8000)
else()
	set(MILKJAM_STACK_SIZE 0x4000)
endif()
target_compile_definitions(milkjam PRIVATE
	PICO_STACK_SIZE=${MILKJAM_STACK_SIZE}
	# core1 (ビデオ出力走査線+PSG音声タイマー) のスタックは2KB明示指定
	# (PSG音声ISRの入れ子実行分を含めて2KBで十分 — 音声込みで実績のある構成と同じ値。
	#  PICO_CORE1_STACK_SIZEの省略時はPICO_STACK_SIZEに追随するため明示が必要)
	PICO_CORE1_STACK_SIZE=0x800
)

# SCRATCH_Y (core0スタック領域) を64KBに拡大 (IchigoJam_Pのmemmap_ichigojam_p.ldの意図をRP2350のメモリマップで再現)
# RP2350 SRAM 520KB = RAM 452KB + SCRATCH_X 4KB + SCRATCH_Y 64KB
#※RP2040 (pico/pico_w) では memmap_ichigojam_rp2040.ld (RAM 244KB + SCRATCH_X 4KB + SCRATCH_Y 16KB、
#  IchigoJam-RP2040Zeroと同一構成) を使用する
if(PICO_PLATFORM MATCHES "^rp2350")
	pico_set_linker_script_var(milkjam RAM_LENGTH 0x71000)
	pico_set_linker_script_var(milkjam SCRATCH_X_ORIGIN 0x20071000)
	pico_set_linker_script_var(milkjam SCRATCH_Y_ORIGIN 0x20072000)
	pico_set_linker_script_var(milkjam SCRATCH_Y_LENGTH 0x10000)
else()
	pico_set_linker_script(milkjam ${CMAKE_CURRENT_LIST_DIR}/memmap_ichigojam_rp2040.ld)
endif()

# CYW43ピン/WL_GPIO定義 (Wボードのヘッダと同一値。ヘッダ側は#ifndefガード付きのため二重定義は無害)。
# 非WiFiボード (pico/pico2) ではボードヘッダにこれらが無いためここで補う (コードがコンパイルできるようにするだけで、
# 実行時はMILKJAM_NO_WIFIでcyw43_arch_initを呼ばないためWiFi機能は無効のまま — DVI/NTSC/BASICは通常動作)
target_compile_definitions(milkjam PRIVATE
	CYW43_WL_GPIO_COUNT=3
	CYW43_WL_GPIO_LED_PIN=0
	CYW43_WL_GPIO_SMPS_PIN=1
	CYW43_WL_GPIO_VBUS_PIN=2
	CYW43_PIN_WL_DYNAMIC=0
	# SWITCHによるsysクロック切替 (157.5MHz↔270MHz) に合わせてCYW43のPIO SPI分周比を
	# 再調整するための動的divider (固定のままだとSPI速度がクロックに比例して変動し
	# 規格速度を超えてエラー復旧がcore0を圧迫する)
	CYW43_PIO_CLOCK_DIV_DYNAMIC=1
	CYW43_DEFAULT_PIN_WL_REG_ON=23
	CYW43_DEFAULT_PIN_WL_DATA_OUT=24
	CYW43_DEFAULT_PIN_WL_DATA_IN=24
	CYW43_DEFAULT_PIN_WL_HOST_WAKE=24
	CYW43_DEFAULT_PIN_WL_CLOCK=29
	CYW43_DEFAULT_PIN_WL_CS=25
)
# 非WiFiボード (pico/pico2): WiFi機能を実行時に無効化 (MILKJAM_NO_WIFI)
if(PICO_BOARD STREQUAL "pico" OR PICO_BOARD STREQUAL "pico2")
	target_compile_definitions(milkjam PRIVATE MILKJAM_NO_WIFI=1)
endif()

target_link_libraries(milkjam PUBLIC
	pico_stdlib
	pico_multicore
	pico_util
	tinyusb_host
	tinyusb_board
	hardware_flash
	hardware_watchdog
	hardware_adc
	hardware_pwm
	hardware_dma
	hardware_i2c
	hardware_spi
	hardware_sleep
	hardware_pio
	pico_cyw43_arch_lwip_threadsafe_background
	pico_lwip_sntp
)
if(NOT MILKJAM_USE_HSTX)
	target_link_libraries(milkjam PUBLIC
		libdvi
		libsprite
	)
endif()

# WS.LED (WS2812B) はPIOで波形を生成する (CPUの長時間割込み禁止を避ける)
pico_generate_pio_header(milkjam ${CMAKE_CURRENT_LIST_DIR}/src/ws2812.pio)

# pico_enable_stdio_usb(milkjam 0)
pico_enable_stdio_uart(milkjam 1)

# create map/bin/hex file etc.
pico_add_extra_outputs(milkjam)

# 診断用: NTSCとUSBだけを残し、WiFi/起動LED/センサー/OLEDを無効化する
option(MILKJAM_MINIMAL_NTSC "Disable WiFi, heartbeat, sensors, and OLED for NTSC diagnosis" OFF)
if(MILKJAM_MINIMAL_NTSC)
    target_compile_definitions(milkjam PRIVATE MILKJAM_MINIMAL_NTSC=1)
endif()
option(MILKJAM_BOOT_TRACE "Trace startup stages and long USB task calls" OFF)
if(MILKJAM_BOOT_TRACE)
    target_compile_definitions(milkjam PRIVATE MILKJAM_BOOT_TRACE=1)
endif()
if(DEFINED NTSCV_BOOT_TESTPATTERN)
    target_compile_definitions(milkjam PRIVATE NTSCV_BOOT_TESTPATTERN=${NTSCV_BOOT_TESTPATTERN})
endif()
