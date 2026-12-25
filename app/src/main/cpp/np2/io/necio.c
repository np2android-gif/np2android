#include	"compiler.h"
#include	"cpucore.h"
#include	"pccore.h"
#include	"iocore.h"
#if defined(CPUCORE_IA32)
#include	"bios/biosmem.h"
#if defined(SUPPORT_CL_GD5430)
#include	"wab/cirrus_vga_extern.h"
#endif
#endif


// ---- I/O

static void IOOUTCALL necio_o0439(UINT port, REG8 dat) {

	necio.port0439 = dat;
	(void)port;
}

static void IOOUTCALL necio_o043d(UINT port, REG8 dat) {

	switch(dat) {
		case 0x10:
			CPU_ITFBANK = 1;
			break;

		case 0x12:
			CPU_ITFBANK = 0;
			break;
	}
	(void)port;
}


#if defined(CPUCORE_IA32)
/*
 * ANDROID-CPU586: I/O 43Bh。bit2 = 1 で 15〜16MB を RAM、0 で窓 (PEGC・BIOS) にする。586 のときだけある。
 * FreeBSD (PC-98) のローダーは、bit2 を立てて読み返せて、0:0401h (1〜16MB の量、128KB 単位) が 120 以上のときだけ
 * 16MB より上のメモリを使う。Windows に見えるメモリを変えないように、0401h は BIOS の初期化では 112 (14MB) のままにして、
 * ゲストが RAM を選んだときに 120 にする。
 * ウィンドウアクセラレータを使うときは、その窓が 15〜16MB に来るので、RAM にはできない (bit2 は 0 のまま)
 */
#define	NECIO_43B_RAM	0x04

static void necio_setram16(void) {

	ia32_setextram16((CPU_MODE586) && (CPU_PORT043B & NECIO_43B_RAM));
}

static void IOOUTCALL necio_o043b(UINT port, REG8 dat) {

#if defined(SUPPORT_CL_GD5430)
	if (np2clvga.enabled) {
		dat &= ~NECIO_43B_RAM;
	}
#endif
	CPU_PORT043B = (UINT8)dat;
	necio_setram16();
	if (pccore.extmem >= 15) {
		if ((dat & NECIO_43B_RAM) && (mem[MEMB_EXPMMSZ] == (14 << 3))) {
			mem[MEMB_EXPMMSZ] = 15 << 3;
		}
		else if ((!(dat & NECIO_43B_RAM)) && (mem[MEMB_EXPMMSZ] == (15 << 3))) {
			mem[MEMB_EXPMMSZ] = 14 << 3;
		}
	}
	(void)port;
}

static REG8 IOINPCALL necio_i043b(UINT port) {

	(void)port;
	return((REG8)CPU_PORT043B);
}
#endif


// ---- I/F

void necio_reset(const NP2CFG *pConfig) {

	necio.port0439 = 0xff;

	(void)pConfig;
}

void necio_bind(void) {

	iocore_attachout(0x0439, necio_o0439);

	if (!(pccore.model & PCMODEL_EPSON)) {
		iocore_attachout(0x043d, necio_o043d);
	}
#if defined(CPUCORE_IA32)	/* ANDROID-CPU586 */
	if (CPU_MODE586) {
		iocore_attachout(0x043b, necio_o043b);
		iocore_attachinp(0x043b, necio_i043b);
	}
	necio_setram16();
#endif
}

