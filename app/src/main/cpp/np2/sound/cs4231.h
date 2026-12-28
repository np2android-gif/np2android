/**
 * @file	cs4231.h
 * @brief	Interface of the CS4231
 */

/* ANDROID-WSS: NP21/W rev107 (sound/cs4231.h) から取り込んだ。Windows 2000 の Mate-X PCM のドライバが
 * 頼る再生のカウンタ (I14・I15) の PI 割り込みと、16 ビットのリトル エンディアンの再生のため。
 * 取り込み元は修正 BSD ライセンス (NP2 developer team)。マルチスレッドの部分は外した */

#pragma once

#include "sound.h"
#include "io/dmac.h"

enum {
	CS4231_BUFFERS	= (1 << 11),
	CS4231_BUFMASK	= (CS4231_BUFFERS - 1),
	CS4231_MAXDMAREADBYTES	= (1 << 9),
	CS4231_PIOBUFFERS = (CS4231_BUFFERS / 2)
};

typedef struct {
	UINT8	adc_l;				// 0
	UINT8	adc_r;				// 1
	UINT8	aux1_l;				// 2
	UINT8	aux1_r;				// 3
	UINT8	aux2_l;				// 4
	UINT8	aux2_r;				// 5
	UINT8	dac_l;				// 6
	UINT8	dac_r;				// 7
	UINT8	datafmt;			// 8
	UINT8	iface;				// 9
	UINT8	pinctrl;			// a
	UINT8	errorstatus;		// b
	UINT8	mode_id;			// c
	UINT8	loopctrl;			// d
	UINT8	playcount[2];		// e-f
	UINT8	featurefunc[2];		// 10-11
	UINT8	line_l;				// 12
	UINT8	line_r;				// 13
	UINT8	timer[2];			// 14-15
	UINT8	reserved1;			// 16
	UINT8	reserved2;			// 17
	UINT8	featurestatus;		// 18
	UINT8	chipid;				// 19
	UINT8	monoinput;			// 1a
	UINT8	reserved3;			// 1b
	UINT8	cap_datafmt;		// 1c
	UINT8	reserved4;			// 1d
	UINT8	cap_basecount[2];	// 1e-1f
} CS4231REG;

typedef struct {
	UINT		bufsize;		// 再生用の環状バッファの大きさ
	UINT		bufdatas;		// = (bufwpos - bufpos) & CS4231_BUFMASK
	UINT		bufpos;			// バッファの読み出し位置
	UINT		bufwpos;		// バッファの書き込み位置
	UINT32		pos12;
	UINT32		step12;

	UINT8		enable;
	UINT8		portctrl;
	UINT8		dmairq;
	UINT8		dmach;
	UINT16		port[16];		// I/O ポート (0: F40h、1: ID のポート、5: F4Ah)
	UINT8		adrs;			// F40h の値 (IRQ・DMA)
	UINT8		index;			// Index Address Register
	UINT8		intflag;		// Status Register
	UINT8		outenable;
	UINT8		extfunc;
	UINT8		extindex;

	/* ANDROID-WSSCOMP: 前は使っていなかった timer・timercounter の場所。大きさと並びは変えない (ステートの形式) */
	UINT16		adpcmstat;		// ADPCM の刻みの番号 (左 bit0～6・右 bit7～13)、bit14 は次に読むのが上の 4 ビット
	SINT32		adpcmsamp;		// ADPCM の今の値 (左が下位 16 ビット・右が上位 16 ビット)

	CS4231REG	reg;
	UINT8		buffer[CS4231_BUFFERS];

	UINT8		devvolume[0x100];	// F4Bh のミキサー

	SINT32		totalsample;	// PI 割り込みまでのバイト数の数え
} _CS4231, *CS4231;

/* ANDROID-WSS: a31 までのステートの CS4231 (118 のとき音の節の最後にある)。statsave.c で古い形式を読むのに使う */
typedef struct {
	UINT		bufsize;
	UINT		bufdatas;
	UINT		bufpos;
	UINT32		pos12;
	UINT32		step12;

	UINT8		enable;
	UINT8		portctrl;
	UINT8		dmairq;
	UINT8		dmach;
	UINT16		port[8];
	UINT8		adrs;
	UINT8		index;
	UINT8		intflag;
	UINT8		outenable;
	UINT8		extfunc;
	UINT8		extindex;

	CS4231REG	reg;
	UINT8		buffer[1 << 9];
} _CS4231_A31;

typedef struct {
	UINT	rate;
} CS4231CFG;


#ifdef __cplusplus
extern "C"
{
#endif

// Index Address Register (R0) F44h
#define TRD (1 << 5)	// Transfer Request Disable
#define MCE (1 << 6)	// Mode Change Enable
#define INIT (1 << 7)	// Initialization

// Status Register (R2) F46h
#define INt (1 << 0)	// Interrupt Status
#define PRDY (1 << 1)	// Playback Data Ready (PIO)
#define PLR (1 << 2)
#define PULR (1 << 3)
#define SER (1 << 4)	// Sample Error
#define CRDY (1 << 5)	// Capture Data Ready
#define CLR (1 << 6)
#define CUL (1 << 7)

// Interface Configuration (I9)
#define PEN (1 << 0)	// Playback Enable
#define CEN (1 << 1)	// Capture Enable
#define SDC (1 << 2)	// Single DMA Channel
#define CAL0 (1 << 3)
#define CAL1 (1 << 4)
#define PPIO (1 << 6)	// Playback PIO
#define CPIO (1 << 7)	// Capture PIO

// Error Status and Initialization (I11)
#define ACI (1 << 5)	// Auto-calibrate In-Progress

// Pin Control (I10)
#define IEN (1 << 1)	// Interrupt Enable
#define DEN (1 << 3)

// MODE and ID (I12)
#define MODE2 (1 << 6)

// Alternate Feature Status (I24)
#define PI (1 << 4)		// Playback Interrupt
#define CI (1 << 5)		// Capture Interrupt
#define TI (1 << 6)		// Timer Interrupt

void cs4231_dma(NEVENTITEM item);
REG8 DMACCALL cs4231dmafunc(REG8 func);
void cs4231_datasend(REG8 dat);
REG8 cs4231_capsilence(void);	/* ANDROID-WSSCAP */

void cs4231_initialize(UINT rate);
void cs4231_setvol(UINT vol);

void cs4231_reset(void);
void cs4231_update(void);
UINT cs4231_aheadfill(void);
BOOL cs4231_isahead(void);
void cs4231_control(UINT index, REG8 dat);

void cs4231_adpcmreset(BOOL state);	/* ANDROID-WSSCOMP */
void SOUNDCALL cs4231_getpcm(CS4231 cs, SINT32 *pcm, UINT count);

#ifdef __cplusplus
}
#endif
