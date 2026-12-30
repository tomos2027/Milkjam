/*
	Configuration file for Milkjam wiring (Raspberry Pi Pico 2 W / Pico W + ILI9341 LCD + MMC card)

	Milkjam (IchigoJam compatible board) pin assignment shared with the Milkjam firmware:
	LCD and SD card are connected to the SAME SPI1 bus (time-shared by CS).

	LCD (SPI1): CS=GP13, DC=GP16, RESET=GP12, SCK=GP14, MOSI=GP15 (no MISO line)
	SD  (SPI1): CS=GP6, DETECT=GP7, MISO=GP8, CLK=GP10, MOSI=GP11
	SOUND OUT : GP20 (PWM)
	Note: GP23/24/25/29 are used by the CYW43 WiFi chip and must not be touched.

	Peripheral assignment (I/O bits follow Milkjam IoTPad port numbering):

	bit 0 = IN1  GP27 (ADC1)
	bit 1 = IN2  GP26 (ADC0)
	bit 2 = GP3      (substitute for IN3:  GP6 is used by SD card; also USESPI CS)
	bit 3 = GP4      (substitute for IN4:  GP7 is used by SD card detect; also I2C SDA)
	bit 4 = GP0      (substitute for OUT1: GP8 is used by SD card; also UART TX)
	bit 5 = OUT2 GP9
	bit 6 = GP1      (substitute for OUT3: GP10 is used by SD card; also UART RX)
	bit 7 = GP5      (substitute for OUT4: GP11 is used by SD card; also I2C SCL)
	bit 8 = OUT5 GP22
	bit 9 = OUT6 GP21
	bit10 = BTN  GP28 (ADC2, button to GND)
	bit11 = LED  GP2
	bit12 = SOUND GP20 (also used by PWM sound; do not use both at the same time)
	bit13 = GP27 (same as bit0; only 13 free pins are available)
	bit14 = GP26 (same as bit1)
	bit15 = GP9  (same as bit5)
*/

//                     31     24      16       8       0
//                      |      |       |       |       |
#define GPIO_ALL_MASK 0x1C1C023F
// 0001 1100 0001 1100 0000 0010 0011 1111
// = GP0-5, GP9, GP20-22, GP26-28 (SD/LCD pins and CYW43 pins are excluded)

// IO settings
#define IO_SPI_CS 3
#define IO_SPI_SSPCR0 ((volatile unsigned int*)(SPI1_BASE + SPI_SSPCR0_OFFSET))
#define IO_I2C_SDA 4
#define IO_I2C_SCL 5
#define IO_I2C_CH i2c0
#define IO_PWM1 2
#define IO_PWM2 1
#define IO_PWM3 0
#define IO_PWM1_SLICE 1
#define IO_PWM2_SLICE 0
#define IO_PWM3_SLICE 0
#define IO_PWM1_CHANNEL PWM_CHAN_A
#define IO_PWM2_CHANNEL PWM_CHAN_B
#define IO_PWM3_CHANNEL PWM_CHAN_A
#define IO_UART_TX 0
#define IO_UART_RX 1
#define IO_UART_CH uart0
#define IO_UART_IRQ UART0_IRQ
#define IO_ADC0 26
#define IO_ADC1 27
#define IO_ADC2 28
#define IO_ADC3 29      // case label only; the physical pin is IO_ADC3_PORT below
#define IO_ADC3_PORT 28 // GP29 is used by CYW43 WiFi; ANA(3) reads GP28 (ADC2) instead
#define IO_GPIO0  27 // IN1
#define IO_GPIO1  26 // IN2
#define IO_GPIO2  3  // (IN3 substitute, also USESPI CS)
#define IO_GPIO3  4  // (IN4 substitute, also I2C SDA)
#define IO_GPIO4  0  // (OUT1 substitute, also UART TX)
#define IO_GPIO5  9  // OUT2
#define IO_GPIO6  1  // (OUT3 substitute, also UART RX)
#define IO_GPIO7  5  // (OUT4 substitute, also I2C SCL)
#define IO_GPIO8  22 // OUT5
#define IO_GPIO9  21 // OUT6
#define IO_GPIO10 28 // BTN
#define IO_GPIO11 2  // LED
#define IO_GPIO12 20 // SOUND OUT (also PWM audio)
#define IO_GPIO13 27 // same as bit0 (IN1)
#define IO_GPIO14 26 // same as bit1 (IN2)
#define IO_GPIO15 9  // same as bit5 (OUT2)

// Bit <-> GPIO conversion macros for IN()/OUT()/IN8L/OUT8H/IN16/OUT16 etc.
// Low byte (bits 0-7): GP27,26,3,4,0,9,1,5
#ifndef io_gpio_outl_conversion
#define io_gpio_outl_conversion(a) (\
		(((a)&0x01)<<27) | (((a)&0x02)<<25) |\
		(((a)&0x04)<<1)  | (((a)&0x08)<<1) |\
		(((a)&0x10)>>4)  | (((a)&0x20)<<4) |\
		(((a)&0x40)>>5)  | (((a)&0x80)>>2) \
	)
#endif
#ifndef io_gpio_inl_conversion
#define io_gpio_inl_conversion(a) (\
		(((a)>>27)&0x01) | (((a)>>25)&0x02) |\
		(((a)>>1)&0x0c)  |\
		(((a)<<4)&0x10)  | (((a)>>4)&0x20) |\
		(((a)<<5)&0x40)  | (((a)<<2)&0x80) \
	)
#endif
// High byte (bits 8-15): GP22,21,28,2,20,27,26,9
#ifndef io_gpio_outh_conversion
#define io_gpio_outh_conversion(a) (\
		(((a)&0x01)<<22) | (((a)&0x02)<<20) |\
		(((a)&0x04)<<26) | (((a)&0x08)>>1) |\
		(((a)&0x10)<<16) | (((a)&0x20)<<22) |\
		(((a)&0x40)<<20) | (((a)&0x80)<<2) \
	)
#endif
#ifndef io_gpio_inh_conversion
#define io_gpio_inh_conversion(a) (\
		(((a)>>22)&0x01) | (((a)>>20)&0x02) |\
		(((a)>>26)&0x04) | (((a)<<1)&0x08) |\
		(((a)>>16)&0x10) | (((a)>>22)&0x20) |\
		(((a)>>20)&0x40) | (((a)>>2)&0x80) \
	)
#endif

// Buttons settings (all pins are free on Milkjam wiring; wire buttons to GND to use)
#define GPIO_KEYUP 26    // IN2
#define GPIO_KEYLEFT 21  // OUT6
#define GPIO_KEYRIGHT 22 // OUT5
#define GPIO_KEYDOWN 27  // IN1
#define GPIO_KEYSTART 9  // OUT2
#define GPIO_KEYFIRE 28  // BTN (ADC2)

// Audio settings (Milkjam sound output: GP20)
// Use pwm_gpio_to_slice_num()/pwm_gpio_to_channel() as the slice number
// differs between RP2040 (slice 2) and RP2350 (slice 10)
#define AUDIO_PORT 20
#define AUDIO_SLICE pwm_gpio_to_slice_num(AUDIO_PORT)
#define AUDIO_CHAN pwm_gpio_to_channel(AUDIO_PORT)

// LCD settings (SPI1, shared with SD card)
#define LCD_CS 13
#define LCD_DC 16
#define LCD_RESET 12
#define LCD_SPI_TX 15
#define LCD_SPI_RX 8  // no LCD MISO on Milkjam wiring; GP8 (SD MISO) is muxed instead, so getColor()/G_COLOR does not work
#define LCD_SPI_SCK 14
#define LCD_SPICH spi1
#define LCD_COLUMN_RES 240
#define LCD_ROW_RES 320
#define LCD_SPI_BAUDRATE (31500000)   // 31.5 MHz: proven speed on Milkjam firmware
#define LCD_SPI_BAUDRATE_R (15000000)

// File system SPI settings (SPI1, shared with LCD)
#define SD_SPI_CS 6
#define SD_SPI_TX 11
#define SD_SPI_RX 8
#define SD_SPI_SCK 10
#define SD_SPICH spi1
#define SD_SPI_BAUDRATE (10000000)    // lower this (e.g. 4000000) if the card fails to init

// LCD and SD card share the same SPI peripheral (SPI1): each driver re-selects
// its own baudrate when asserting CS (see ili9341_spi.c / pico-sdmm.c)
#define LCD_SD_SHARED_SPI 1

// WiFi builds (Pico W / Pico 2 W) need RAM for CYW43/lwIP/mbedtls:
// 176KB follows upstream pico_w_ili9341.h (RP2350 adds +256KB extended object,
// which would overflow the 512KB RAM with the WiFi stack if this were 192)
#define KMBASIC_OBJECT_KBYTES 176
