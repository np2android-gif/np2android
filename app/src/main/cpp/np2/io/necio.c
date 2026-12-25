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
 * FreeBSD は起動の始めに、BIOS の作業領域 (0:0400h から) をテキスト VRAM の A1400h に写し、ローダーは 43Bh に書いた後で
 * その写しの方を読む。写しがあれば (0401h・0594h と同じ値なら)、写しも一緒に変える
 * ウィンドウアクセラレータを使うときは、その窓が 15〜16MB に来るので、RAM にはできない (bit2 は 0 のまま)
 */
#define	NECIO_43B_RAM	0x04
#define	NECIO_WORKCOPY	0xa1000		/* FreeBSD の写し: 0:0400h → A1400h */

static void necio_setram16(void) {

	ia32_setextram16((CPU_MODE586) && (CPU_PORT043B & NECIO_43B_RAM));
}

static void necio_setexpmmsz(UINT8 from, UINT8 to) {

	if ((mem[NECIO_WORKCOPY + MEMB_EXPMMSZ] == from) &&
		(!memcmp(mem + NECIO_WORKCOPY + 0x0594, mem + 0x0594, 2))) {
		mem[NECIO_WORKCOPY + MEMB_EXPMMSZ] = to;
	}
	if (mem[MEMB_EXPMMSZ] == from) {
		mem[MEMB_EXPMMSZ] = to;
	}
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
		if (dat & NECIO_43B_RAM) {
			necio_setexpmmsz(14 << 3, 15 << 3);
		}
		else {
			necio_setexpmmsz(15 << 3, 14 << 3);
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

