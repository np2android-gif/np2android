#include	"compiler.h"
#include	"timemng.h"
#include	"pccore.h"
#include	"iocore.h"
#include	"calendar.h"
#include	"cpucore.h"		/* ANDROID-HRTIMER */


// ---- I/O

static void IOOUTCALL upd4990_o20(UINT port, REG8 dat) {

	REG8	mod;
	REG8	cmd;

	mod = dat ^ uPD4990.last;
	uPD4990.last = (UINT8)dat;

	if (dat & 0x08) {										// STB
		if (mod & 0x08) {
			cmd = uPD4990.parallel;
			if (cmd == 7) {
				cmd = uPD4990.serial & 0x0f;
			}
			switch(cmd) {
				case 0x00:			// register hold
					uPD4990.regsft = 0;
					break;

				case 0x01:			// register shift
					uPD4990.regsft = 1;
					uPD4990.pos = (UPD4990_REGLEN * 8) - 1;
					uPD4990.cdat = uPD4990.reg[UPD4990_REGLEN - 1] & 1;
					break;

				case 0x02:			// time set	/ counter hold
					uPD4990.regsft = 0;
					break;

				case 0x03:			// time read
					uPD4990.regsft = 0;
					ZeroMemory(uPD4990.reg, sizeof(uPD4990.reg));
					calendar_get(uPD4990.reg + UPD4990_REGLEN - 6);
					uPD4990.cdat = uPD4990.reg[UPD4990_REGLEN - 1] & 1;
					// uPD4990 Happy!! :)
					uPD4990.reg[UPD4990_REGLEN - 7] = 0x01;
					break;
#if 0
				case 0x04:			// TP=64Hz
				case 0x05:			// TP=256Hz
				case 0x06:			// TP=2048Hz
				case 0x07:			// TP=4096Hz
				case 0x08:			// TP=1sec interrupt
				case 0x09:			// TP=10sec interrupt
				case 0x0a:			// TP=30sec interrupt
				case 0x0b:			// TP=60sec interrupt
				case 0x0c:			// interrupt reset
				case 0x0d:			// interrupt start
				case 0x0e:			// interrupt stop
				case 0x0f:			// test..
					break;
#endif
			}
		}
	}
	else if (dat & 0x10) {								// CLK
		if (mod & 0x10) {
			if (uPD4990.parallel == 7) {
				uPD4990.serial >>= 1;
			}
			if ((uPD4990.regsft) && (uPD4990.pos)) {
				uPD4990.pos--;
			}
			uPD4990.cdat = (uPD4990.reg[uPD4990.pos / 8] >>
												((~uPD4990.pos) & 7)) & 1;
		}
	}
	else {													// DATA
		uPD4990.parallel = dat & 7;
		if (uPD4990.parallel == 7) {
			uPD4990.serial &= 0x0f;
			uPD4990.serial |= (dat >> 1) & 0x10;
		}
		if (dat & 0x20) {
			uPD4990.reg[uPD4990.pos / 8] |= (0x80 >> (uPD4990.pos & 7));
		}
		else {
			uPD4990.reg[uPD4990.pos / 8] &= ~(0x80 >> (uPD4990.pos & 7));
		}
	}
	(void)port;
}


// ---- ANDROID-HRTIMER: PC-9821 の高分解能タイマー
/* NP21/W rev107 (io/upd4990.c・bios/bios.c・bios/bios1c.c の SUPPORT_HRTIMER) と同じ動き。
 * NP21/W: 修正 BSD ライセンス (SimK 氏・NP2 developer team)。
 * - 1/64 秒ごとのイベントで、0000:04F1〜04F3 の時刻 (下 22 ビットが 0 時からの 1/32 秒、
 *   上 2 ビットが経過日数) を 1/32 秒ごとに 1 足し、IRQ15 を I/O 128h で決めた間隔で出す。
 * - I/O 128h: 書くと IRQ15 の間隔 (0: 1/64 秒、1: 1/32 秒、2: 止める、3: 1/16 秒)、読むと IRQ15 を下ろして間隔を返す。
 * - I/O 22h: 書いた値を読み返す。
 * Windows 98 (PC-98 版) は起動のとき INT 1Ch AH=80h でこの時刻を読み、0000:04F1 を直接読み書きする。
 * これが無いと時計が 0:00 のまま進まず、セットアップの「日付と時刻」が応答しなくなる。
 * 機種によらず有効 (NP21/W と同じ)。 */

static void hrtimer_setevent(NEVENTPOSITION absolute) {

	nevent_set(NEVENT_HRTIMER, pccore.baseclock * pccore.multiple / 64,
										upd4990_hrtimer_proc, absolute);
}

void upd4990_hrtimer_proc(NEVENTITEM item) {

	UINT32	t;

	if (uPD4990HRT.div) {
		uPD4990HRT.divcounter++;
		if (uPD4990HRT.divcounter >= 64 / uPD4990HRT.div) {
			uPD4990HRT.divcounter = 0;
			pic_setirq(15);
		}
	}
	uPD4990HRT.divcounter32++;
	if (uPD4990HRT.divcounter32 >= 2) {
		uPD4990HRT.divcounter32 = 0;
		t = LOADINTELDWORD(mem + 0x04f1) + 1;
		if ((t & 0x3fffff) >= (24 * 60 * 60 * 32)) {	// 日付が変わった
			t = ((t & (~0x3fffff)) + 0x400000) & 0xffffff;
		}
		t = (t & 0xffffff) | (mem[0x04f4] << 24);		// 0000:04F4 は変えない
		STOREINTELDWORD(mem + 0x04f1, t);
	}
	hrtimer_setevent(NEVENT_RELATIVE);
	(void)item;
}

static void IOOUTCALL upd4990_o22(UINT port, REG8 dat) {

	uPD4990HRT.io22 = dat;
	(void)port;
}

static REG8 IOINPCALL upd4990_i22(UINT port) {

	(void)port;
	return((REG8)uPD4990HRT.io22);
}

static void IOOUTCALL upd4990_o128(UINT port, REG8 dat) {

	static const UINT8 divtbl[4] = {64, 32, 0, 16};

	uPD4990HRT.div = divtbl[dat & 3];
	(void)port;
}

static REG8 IOINPCALL upd4990_i128(UINT port) {

	pic_resetirq(15);
	(void)port;
	switch(uPD4990HRT.div) {
		case 64:
			return(0x80);

		case 0:
			return(0x82);

		case 16:
			return(0x83);
	}
	return(0x81);
}

/* 初めの状態 (リセットのとき。ステートに "uPD4990HRT" が無いときも、ロードの前にこれにしておく) */
void uPD4990_hrtimer_statreset(void) {

	ZeroMemory(&uPD4990HRT, sizeof(uPD4990HRT));
	uPD4990HRT.div = 32;
}

/* 互換 BIOS の初期化で 0000:04F1〜04F3 に今の時刻を書く (カレンダーと同じ時刻) */
void uPD4990_hrtimer_biosinit(void) {

	_SYSTIME	t;
	UINT32		v;

	if (np2cfg.calendar) {
		timemng_gettime(&t);
	}
	else {
		t = cal.dt;
	}
	v = (((UINT32)t.hour * 60 + t.minute) * 60 + t.second) * 32 + ((UINT32)t.milli * 32) / 1000;
	v |= UPD4990HRT_DAYBITS;
	mem[0x04f1] = (UINT8)v;
	mem[0x04f2] = (UINT8)(v >> 8);
	mem[0x04f3] = (UINT8)(v >> 16);
}

// ---- I/F

static const IOOUT updo20[1] = {upd4990_o20};

void uPD4990_reset(const NP2CFG *pConfig) {

	ZeroMemory(&uPD4990, sizeof(uPD4990));
	uPD4990_hrtimer_statreset();						/* ANDROID-HRTIMER */

	(void)pConfig;
}

void uPD4990_bind(void) {

	iocore_attachsysoutex(0x0020, 0x0cf1, updo20, 1);
	/* ANDROID-HRTIMER: イベントはリセットとロードの後に止まっていれば始める (ロードではステートの残り時間を使う) */
	iocore_attachout(0x0022, upd4990_o22);
	iocore_attachinp(0x0022, upd4990_i22);
	iocore_attachout(0x0128, upd4990_o128);
	iocore_attachinp(0x0128, upd4990_i128);
	if ((uPD4990HRT.div != 0) && (uPD4990HRT.div != 16) && (uPD4990HRT.div != 32) && (uPD4990HRT.div != 64)) {
		uPD4990HRT.div = 32;
	}
	if (!nevent_iswork(NEVENT_HRTIMER)) {
		hrtimer_setevent(NEVENT_ABSOLUTE);
	}
}

