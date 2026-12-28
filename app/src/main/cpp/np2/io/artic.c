#include	"compiler.h"
#include	"cpucore.h"
#include	"pccore.h"
#include	"iocore.h"


/* ANDROID-ARTIC: 時計が途中で止まらないように、クロックの差は符号なしで計算してから符号付きで見る。
 * 元は符号付きのまま 2 倍していたので、CPU_CLOCK が 2^30 を超えると桁あふれ (未定義の動作) になり、
 * x86_64 の -O3 では差が正にならず、数が止まっていた (16 倍で起動から約 27 秒、64 倍で約 7 秒)。
 * arm64 では、a79 までのビルドでも正しい差になる命令が出ていて、止まらなかった */

/* ARTIC の 1 カウント (307.2kHz) の長さ。CPU のクロックの 1/2 が単位 */
static SINT32 artic_getmul(void) {

	if (pccore.cpumode & CPUMODE_8MHZ) {
		return(pccore.multiple * 13);
	}
	return(pccore.multiple * 16);
}

/* 最後に数えた所 (lastclk2) からの時間。単位は同じ。CPU_CLOCK が 2^32 で一周しても正しい */
static SINT32 artic_getpast(void) {

	UINT32	clk;

	clk = CPU_CLOCK + CPU_BASECLOCK - CPU_REMCLOCK;
	return((SINT32)((clk * 2) - (UINT32)artic.lastclk2));
}

void artic_callback(void) {

	SINT32	mul;
	SINT32	leng;

	leng = artic_getpast();
	if (leng > 0) {
		mul = artic_getmul();
		leng /= mul;
		artic.counter = (SINT32)((UINT32)artic.counter + leng);
		artic.lastclk2 = (SINT32)((UINT32)artic.lastclk2 + (leng * mul));
	}
	else if (leng < -(SINT32)pccore.realclock) {
		/* lastclk2 が今より大きく先。時計が止まった後に保存された、前の版のステート。今から数え直す */
		artic.lastclk2 = (SINT32)((UINT32)artic.lastclk2 + leng);
	}
}

static UINT32 artic_getcnt(void) {

	SINT32	leng;

	leng = artic_getpast();
	if (leng > 0) {
		return((UINT32)artic.counter + (leng / artic_getmul()));
	}
	return((UINT32)artic.counter);
}


// ---- I/O

static void IOOUTCALL artic_o5f(UINT port, REG8 dat) {

	(void)port;
	(void)dat;
	CPU_REMCLOCK -= 20;
}

static REG8 IOINPCALL artic_i5c(UINT port) {

	(void)port;
	return((UINT8)artic_getcnt());
}

static REG8 IOINPCALL artic_i5d(UINT port) {

	(void)port;
	return((UINT8)(artic_getcnt() >> 8));
}

static REG8 IOINPCALL artic_i5f(UINT port) {

	(void)port;
	return((UINT8)(artic_getcnt() >> 16));
}


// ---- I/F

void artic_reset(const NP2CFG *pConfig) {

	ZeroMemory(&artic, sizeof(artic));

	(void)pConfig;
}

void artic_bind(void) {

	iocore_attachout(0x005f, artic_o5f);
	iocore_attachinp(0x005c, artic_i5c);
	iocore_attachinp(0x005d, artic_i5d);
	iocore_attachinp(0x005e, artic_i5d);
	iocore_attachinp(0x005f, artic_i5f);
}

REG16 IOINPCALL artic_r16(UINT port) {

	UINT32	cnt;

	cnt = artic_getcnt();
	if (port & 2) {
		cnt >>= 8;
	}
	return((UINT16)cnt);
}

