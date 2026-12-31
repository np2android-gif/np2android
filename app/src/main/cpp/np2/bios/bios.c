/**
 * @file	bios.c
 * @brief	Implementation of BIOS
 */

#include "compiler.h"
#include "bios.h"
#include "biosmem.h"
#include "sxsibios.h"
#include "strres.h"
#include "cpucore.h"
#include "pccore.h"
#include "iocore.h"
#include "lio/lio.h"
#include "vram.h"
#include "fdd/fddfile.h"
#include "fdd/fdd_mtr.h"
#include "fdd/sxsi.h"
#include "fdfmt.h"
#include "dosio.h"
#include "keytable.res"
#include "itfrom.res"
#include "startup.res"
#include "biosfd80.res"


#define	BIOS_SIMULATE

static const char neccheck[] = "Copyright (C) 1983 by NEC Corporation";

typedef struct {
	UINT8	port;
	UINT8	data;
} IODATA;

static const IODATA iodata[] = {
			// DMA
				{0x29, 0x00}, {0x29, 0x01}, {0x29, 0x02}, {0x29, 0x03},
				{0x27, 0x00}, {0x21, 0x00}, {0x23, 0x00}, {0x25, 0x00},
				{0x1b, 0x00}, {0x11, 0x40},

			// PIT
				{0x77, 0x30}, {0x71, 0x00}, {0x71, 0x00},
				{0x77, 0x76}, {0x73, 0xcd}, {0x73, 0x04},
				{0x77, 0xb6},

			// PIC
				{0x00, 0x11}, {0x02, 0x08}, {0x02, 0x80}, {0x02, 0x1d},
				{0x08, 0x11}, {0x0a, 0x10}, {0x0a, 0x07}, {0x0a, 0x09},
				{0x02, 0x7d}, {0x0a, 0x71}};

static const UINT8 msw_default[8] =
							{0x48, 0x05, 0x04, 0x00, 0x01, 0x00, 0x00, 0x6e};


static void bios_itfprepare(void) {

const IODATA	*p;
const IODATA	*pterm;

	crtc_biosreset();
	gdc_biosreset();

	p = iodata;
	pterm = iodata + NELEMENTS(iodata);
	while(p < pterm) {
		iocore_out8(p->port, p->data);
		p++;
	}
}

static void bios_memclear(void) {

	ZeroMemory(mem, 0xa0000);
	ZeroMemory(mem + 0x100000, 0x10000);
	if (CPU_EXTMEM) {
		ZeroMemory(CPU_EXTMEM, CPU_EXTMEMSIZE);
	}
	bios0x18_16(0x20, 0xe1);
	ZeroMemory(mem + VRAM0_B, 0x18000);
	ZeroMemory(mem + VRAM0_E, 0x08000);
	ZeroMemory(mem + VRAM1_B, 0x18000);
	ZeroMemory(mem + VRAM1_E, 0x08000);
#if defined(SUPPORT_PC9821)
	ZeroMemory(vramex, sizeof(vramex));
#endif
}

static void bios_reinitbyswitch(void) {

	UINT8	prxcrt;
	UINT8	prxdupd;
	UINT8	biosflag;
	UINT8	extmem;
	UINT8	boot;

	if (!(pccore.dipsw[2] & 0x80)) {
#if defined(CPUCORE_IA32)
		mem[MEMB_SYS_TYPE] = 0x03;		// 80386～
#else
		mem[MEMB_SYS_TYPE] = 0x01;		// 80286
#endif
	}
	else {
		mem[MEMB_SYS_TYPE] = 0x00;		// V30
	}

	mem[MEMB_BIOS_FLAG0] = 0x01;
	prxcrt = 0x08;
	if (!(pccore.dipsw[0] & 0x01)) {			// dipsw1-1 on
		prxcrt |= 0x40;
	}
	if (gdc.display & (1 << GDCDISP_ANALOG)) {
		prxcrt |= 0x04;							// color16
	}
	if (!(pccore.dipsw[0] & 0x80)) {			// dipsw1-8 on
		prxcrt |= 0x01;
	}
	if (grcg.chip) {
		prxcrt |= 0x02;
	}
	mem[MEMB_PRXCRT] = prxcrt;

	prxdupd = 0x18;
	if (grcg.chip >= 3) {
		prxdupd |= 0x40;
	}
	if (!(pccore.dipsw[1] & 0x80)) {			// dipsw2-8 on
		prxdupd |= 0x20;
	}
	mem[MEMB_PRXDUPD] = prxdupd;

	biosflag = 0x20;
	if (pccore.cpumode & CPUMODE_8MHZ) {
		biosflag |= 0x80;
	}
	biosflag |= mem[0xa3fea] & 7;
	if (pccore.dipsw[2] & 0x80) {
		biosflag |= 0x40;
	}
	mem[MEMB_BIOS_FLAG1] = biosflag;
#if defined(__ANDROID__)	/* ANDROID-BIOS: 新しいキーボード (PC-9801-119 系) の印。NP21/W・np2kai と同じ。
							   Windows 2000 の NTDETECT は 0481h の bit3・bit6 でキーボードの種類を決め、
							   どちらも 0 だと Windows が知らない種類になってキーボードが効かない */
	mem[MEMB_BIOS_FLAG3] |= 0x40;
#endif
#if defined(__ANDROID__)	/* ANDROID-SERIAL: PC-9821 の機能フラグ F8E80h+11h の bit4 (115200bps に対応) を立てる。NP21/W と同じ。
							   Windows 2000 の NTDETECT はこれを見て内蔵の COM1 を FIFO 付き (*nEC1502) と報告する。
							   0 だと *nEC1501 になり、合う INF が無いので「その他のデバイス」になる */
	mem[0xf8e80 + 0x11] |= 0x10;
#endif
	extmem = pccore.extmem;
	extmem = min(extmem, 14);
	mem[MEMB_EXPMMSZ] = (UINT8)(extmem << 3);
	if (pccore.extmem >= 15) {
		mem[0x0594] = pccore.extmem - 15;
	}
	mem[MEMB_CRT_RASTER] = 0x0f;

	// FDD initialize
	SETBIOSMEM32(MEMD_F2DD_POINTER, 0xfd801ad7);
	SETBIOSMEM32(MEMD_F2HD_POINTER, 0xfd801aaf);
	boot = mem[MEMB_MSW5] & 0xf0;
	if (boot != 0x20) {		// 1MB
		fddbios_equip(3, TRUE);
		mem[MEMB_BIOS_FLAG0] |= 0x02;
	}
	else {					// 640KB
		fddbios_equip(0, TRUE);
		mem[MEMB_BIOS_FLAG0] &= ~0x02;
	}
	mem[MEMB_F2HD_MODE] = 0xff;
	mem[MEMB_F2DD_MODE] = 0xff;

#if defined(SUPPORT_CRT31KHZ)
	mem[MEMB_CRT_BIOS] |= 0x80;
#endif
#if defined(SUPPORT_PC9821)
	mem[MEMB_CRT_BIOS] |= 0x04;		// 05/02/03
	mem[0x45c] = 0x40;
#endif
#if defined(__ANDROID__)	/* ANDROID-BIOS: 0045Bh の bit2 は I/O 5Ch のカウンタ (ARTIC) があることを示す。ARTIC はいつも付いているので立てる。
							   Windows 98 のセットアップは、これが 0 だと別の方法で CPU の速さを測り、
							   速い CPU では測った時間が 0 になって「0 で除算」になる */
	mem[0x45b] |= 0x04;
#endif
#if defined(__ANDROID__)	/* ANDROID-HRTIMER: 0000:04F1～04F3 に今の時刻 (高分解能タイマー、NP21/W と同じ) */
	uPD4990_hrtimer_biosinit();
#endif

	// FDC
	if (fdc.support144) {
		mem[MEMB_F144_SUP] |= fdc.equip;
	}

	// IDE initialize
	if (pccore.hddif & PCHDD_IDE) {
		mem[MEMB_SYS_TYPE] |= 0x80;		// IDE
		CPU_AX = 0x8300;
		sasibios_operate();
#if defined(__ANDROID__)	/* ANDROID-W98IDE: NP2kai (bios/bios.c) と同じ。0000:05BAh に IDE の装置のつながりを書く。
							   Windows 98 の IDE ドライバ (ESDI_506) は、これが 0 だと IDE を使わず、互換モードになる。
							   旧機種互換 (HDD 0・1 が CD でなく、2 が CD) のときは HDD だけ */
		{
			const int compmode = (sxsi_getdevtype(0) != SXSIDEV_CDROM && sxsi_getdevtype(1) != SXSIDEV_CDROM &&
								sxsi_getdevtype(2) == SXSIDEV_CDROM && sxsi_getdevtype(3) != SXSIDEV_CDROM);
			if (compmode) {
				mem[0x05ba] = (sxsi_getdevtype(3) == SXSIDEV_HDD ? 0x8 : 0x0) | (sxsi_getdevtype(2) == SXSIDEV_HDD ? 0x4 : 0x0) |
							(sxsi_getdevtype(1) == SXSIDEV_HDD ? 0x2 : 0x0) | (sxsi_getdevtype(0) == SXSIDEV_HDD ? 0x1 : 0x0);
			}
			else {
				mem[0x05ba] = (sxsi_getdevtype(3) != SXSIDEV_NC ? 0x8 : 0x0) | (sxsi_getdevtype(2) != SXSIDEV_NC ? 0x4 : 0x0) |
							(sxsi_getdevtype(1) != SXSIDEV_NC ? 0x2 : 0x0) | (sxsi_getdevtype(0) != SXSIDEV_NC ? 0x1 : 0x0);
			}
		}
#endif
#if defined(__ANDROID__)	/* ANDROID-DISKINIT: 0000:0457h に DA/UA 80h・81h の装置の種類を書く (値は NP21/W の bios.c と同じ)。
							   bit5～3 が 80h、bit2～0 が 81h で、111b はつながっていない。HDD は 010b にして、bit7 (80h)・bit6 (81h) を立てる。
							   Windows 98 のブートディスクの DISKINIT.EXE は、これが 0 だと IDE のディスクを一覧に出さない */
		mem[0x0457] = (sxsi_getdevtype(1) == SXSIDEV_HDD ? 0x42 : 0x07) | (sxsi_getdevtype(0) == SXSIDEV_HDD ? 0x90 : 0x38);
#endif
	}
#if defined(__ANDROID__)	/* ANDROID-W98IDE: NP2kai と同じ */
	else {
		mem[0x05ba] &= ~0x0f;
	}
#endif
}

static void bios_vectorset(void) {

	UINT	i;

	for (i=0; i<0x20; i++) {
		*(UINT16 *)(mem + (i*4)) = *(UINT16 *)(mem + BIOS_BASE + BIOS_TABLE + (i*2));
		SETBIOSMEM16((i * 4) + 2, BIOS_SEG);
	}
	SETBIOSMEM32(0x1e*4, 0xe8000000);
}

static void bios_screeninit(void) {

	REG8	al;

	al = 4;
	al += (pccore.dipsw[1] & 0x04) >> 1;
	al += (pccore.dipsw[1] & 0x08) >> 3;
	bios0x18_0a(al);
}

static void setbiosseed(UINT8 *ptr, UINT size, UINT seedpos) {

	UINT8	x;
	UINT8	y;
	UINT	i;

	x = 0;
	y = 0;
	for (i=0; i<size; i+=2) {
		x += ptr[i + 0];
		y += ptr[i + 1];
	}
	ptr[seedpos + 0] -= x;
	ptr[seedpos + 1] -= y;
}

void bios_initialize(void) {

	BOOL	biosrom;
	OEMCHAR	path[MAX_PATH];
	FILEH	fh;
	UINT	i;
	UINT32	tmp;
	UINT	pos;

	biosrom = FALSE;
	getbiospath(path, str_biosrom, NELEMENTS(path));
	fh = file_open_rb(path);
	if (fh != FILEH_INVALID) {
		biosrom = (file_read(fh, mem + 0x0e8000, 0x18000) == 0x18000);
		file_close(fh);
	}
	if (biosrom) {
		TRACEOUT(("load bios.rom"));
		pccore.rom |= PCROM_BIOS;
		// PnP BIOSを潰す
		for (i=0; i<0x10000; i+=0x10) {
			tmp = LOADINTELDWORD(mem + 0xf0000 + i);
			if (tmp == 0x506e5024) {
				TRACEOUT(("found PnP BIOS at %.5x", 0xf0000 + i));
				mem[0xf0000 + i] = 0x6e;
				mem[0xf0002 + i] = 0x24;
				break;
			}
		}
	}
	else {
		CopyMemory(mem + 0x0e8000, nosyscode, sizeof(nosyscode));
		if ((!biosrom) && (!(pccore.model & PCMODEL_EPSON))) {
			CopyMemory(mem + 0xe8dd8, neccheck, 0x25);
			pos = LOADINTELWORD(itfrom + 2);
			CopyMemory(mem + 0xf538e, itfrom + pos, 0x27);
		}
		setbiosseed(mem + 0x0e8000, 0x10000, 0xb1f0);
	}

#if defined(SUPPORT_PC9821)
	getbiospath(path, OEMTEXT("bios9821.rom"), NELEMENTS(path));
	fh = file_open_rb(path);
	if (fh != FILEH_INVALID) {
		if (file_read(fh, mem + 0x0d8000, 0x2000) == 0x2000) {
			// IDE BIOSを潰す
			TRACEOUT(("load bios9821.rom"));
			STOREINTELWORD(mem + 0x0d8009, 0);
		}
		file_close(fh);
	}
#if defined(BIOS_SIMULATE)
	mem[0xf8e80] = 0x98;
	mem[0xf8e81] = 0x21;
	mem[0xf8e82] = 0x1f;
	mem[0xf8e83] = 0x20;	// Model Number?
	mem[0xf8e84] = 0x2c;
	mem[0xf8e85] = 0xb0;

	// mem[0xf8eaf] = 0x21;		// <- これって何だっけ？
#endif
#endif

#if defined(BIOS_SIMULATE)
	CopyMemory(mem + BIOS_BASE, biosfd80, sizeof(biosfd80));
	if (!biosrom) {
		lio_initialize();
	}

	for (i=0; i<8; i+=2) {
		STOREINTELWORD(mem + 0xfd800 + 0x1aaf + i, 0x1ab7);
		STOREINTELWORD(mem + 0xfd800 + 0x1ad7 + i, 0x1adf);
		STOREINTELWORD(mem + 0xfd800 + 0x2361 + i, 0x1980);
	}
	CopyMemory(mem + 0xfd800 + 0x1ab7, fdfmt2hd, sizeof(fdfmt2hd));
	CopyMemory(mem + 0xfd800 + 0x1adf, fdfmt2dd, sizeof(fdfmt2dd));
	CopyMemory(mem + 0xfd800 + 0x1980, fdfmt144, sizeof(fdfmt144));

	SETBIOSMEM16(0xfffe8, 0xcb90);
	SETBIOSMEM16(0xfffec, 0xcb90);
	mem[0xffff0] = 0xea;
	STOREINTELDWORD(mem + 0xffff1, 0xfd800000);

	CopyMemory(mem + 0x0fd800 + 0x0e00, keytable[0], 0x300);

	CopyMemory(mem + ITF_ADRS, itfrom, sizeof(itfrom));
	mem[ITF_ADRS + 0x7ff0] = 0xea;
	STOREINTELDWORD(mem + ITF_ADRS + 0x7ff1, 0xf8000000);
	if (pccore.model & PCMODEL_EPSON) {
		mem[ITF_ADRS + 0x7ff1] = 0x04;
	}
	else if ((pccore.model & PCMODELMASK) == PCMODEL_VM) {
		mem[ITF_ADRS + 0x7ff1] = 0x08;
	}
	setbiosseed(mem + 0x0f8000, 0x08000, 0x7ffe);
#else
	fh = file_open_c("itf.rom");
	if (fh != FILEH_INVALID) {
		file_read(fh, mem + ITF_ADRS, 0x8000);
		file_close(fh);
		TRACEOUT(("load itf.rom"));
	}
#endif

#if defined(__ANDROID__)	/* ANDROID-W98IDE: NP2kai の BIOS I/O エミュレーションと同じ形。INT 1Bh の入口を
							   「NOP(フック) OUT DX,AL NOP(フック) IRET」にする。出す I/O が無いときは IRET へ飛ぶ */
	mem[BIOS_BASE + BIOSOFST_1b + 1] = 0xee;
	mem[BIOS_BASE + BIOSOFST_1b + 2] = 0x90;
	mem[BIOS_BASE + BIOSOFST_1b + 3] = 0xcf;
#endif
#if defined(__ANDROID__)	/* ANDROID-W98DOS: INT 18h の入口も同じ形にする。画面の表示の開始・停止の I/O を出すため (bios18.c) */
	mem[BIOS_BASE + BIOSOFST_18 + 1] = 0xee;
	mem[BIOS_BASE + BIOSOFST_18 + 2] = 0x90;
	mem[BIOS_BASE + BIOSOFST_18 + 3] = 0xcf;
#endif
#if defined(__ANDROID__)	/* ANDROID-V86TIMER: 仮想 86 モードの INT 1Ch のための x86 の命令 (bios1c.c) */
	bios0x1c_initialize();
#endif
	CopyMemory(mem + 0x1c0000, mem + ITF_ADRS, 0x08000);
	CopyMemory(mem + 0x1e8000, mem + 0x0e8000, 0x10000);
}


static void bios_itfcall(void) {

	int		i;

	bios_itfprepare();
	bios_memclear();
	bios_vectorset();
	bios0x09_init();
	bios_reinitbyswitch();
	bios0x18_0c();

	if (!np2cfg.ITF_WORK) {
		for (i=0; i<8; i++) {
			mem[MEMX_MSW + (i*4)] = msw_default[i];
		}
		CPU_FLAGL |= C_FLAG;
	}
	else {
		CPU_DX = 0x43d;
		CPU_AL = 0x10;
		mem[0x004f8] = 0xee;		// out	dx, al
		mem[0x004f9] = 0xea;		// call	far
		SETBIOSMEM16(0x004fa, 0x0000);
		SETBIOSMEM16(0x004fc, 0xffff);
		CPU_FLAGL &= ~C_FLAG;
	}
}


#if defined(__ANDROID__)
/* ANDROID-W98IDE: NP2kai (bios/bios.c) の BIOS I/O エミュレーション (NP21/W ver0.86 rev46 由来) を、
 * INT 1Bh の 8 ビットの I/O だけに絞ったもの。
 * Windows 98 の IDE ドライバは、実モードの INT 1Bh でディスクを読ませ、そのあいだ IDE のポートに罠を掛けて、
 * BIOS が IDE を使っているかを見る。C の BIOS は IDE のポートを通らないので、同じ I/O を
 * INT 1Bh の入口で実際に出す (罠の掛かった V86 のときだけ。積むのは sxsibios.c)。 */
#define BIOSIOEMU_DATA_MAX	20
#define BIOSIOEMU_FLAG_READ	0x02
static struct {
	int		active;
	int		count;
	UINT32	oldEAX;
	UINT32	oldEDX;
	struct {
		UINT8	flag;
		UINT8	data;
		UINT16	port;
	} data[BIOSIOEMU_DATA_MAX];
} biosioemu;

BOOL biosioemu_trapped(UINT port) {

	if (!biosioemu.active) {
		return(FALSE);
	}
	return(cpu_io_is_trapped_vm86(port, 1));
}

void biosioemu_push8(UINT port, REG8 data) {

	if (biosioemu.count < BIOSIOEMU_DATA_MAX) {
		biosioemu.data[biosioemu.count].flag = 0;
		biosioemu.data[biosioemu.count].port = (UINT16)port;
		biosioemu.data[biosioemu.count].data = data;
		biosioemu.count++;
	}
}

void biosioemu_push8_read(UINT port) {

	if (biosioemu.count < BIOSIOEMU_DATA_MAX) {
		biosioemu.data[biosioemu.count].flag = BIOSIOEMU_FLAG_READ;
		biosioemu.data[biosioemu.count].port = (UINT16)port;
		biosioemu.data[biosioemu.count].data = 0;
		biosioemu.count++;
	}
}

static void biosioemu_setop(void) {

	const int idx = biosioemu.count - 1;

	CPU_DX = biosioemu.data[idx].port;
	if (biosioemu.data[idx].flag & BIOSIOEMU_FLAG_READ) {
		mem[CPU_EIP + (CPU_CS << 4)] = 0xec;		// IN AL,DX
	}
	else {
		CPU_AL = biosioemu.data[idx].data;
		mem[CPU_EIP + (CPU_CS << 4)] = 0xee;		// OUT DX,AL
	}
	biosioemu.count--;
}

static void biosioemu_begin(void) {

	if (biosioemu.count == 0) {
		biosioemu.oldEAX = 0;
		biosioemu.oldEDX = 0;
		CPU_EIP += 2;				// IRET へ
	}
	else {
		biosioemu.oldEAX = CPU_EAX;
		biosioemu.oldEDX = CPU_EDX;
		biosioemu_setop();
	}
}

static void biosioemu_proc(void) {

	if (biosioemu.count == 0) {
		CPU_EAX = biosioemu.oldEAX;
		CPU_EDX = biosioemu.oldEDX;
		biosioemu.oldEAX = 0;
		biosioemu.oldEDX = 0;
	}
	else {
		CPU_EIP -= 2;				// もう一度 I/O の命令へ
		biosioemu_setop();
	}
}
#endif

UINT MEMCALL biosfunc(UINT32 adrs) {

	UINT16	bootseg;

	if ((CPU_ITFBANK) && (adrs >= 0xf8000) && (adrs < 0x100000)) {
		// for epson ITF
		return(0);
	}

//	TRACEOUT(("biosfunc(%x)", adrs));
#if defined(CPUCORE_IA32) && defined(TRACE)
	if (CPU_STAT_PAGING) {
		UINT32 pde = MEMP_READ32(CPU_STAT_PDE_BASE);
		if (!(pde & CPU_PDE_PRESENT)) {
			TRACEOUT(("page0: PTE not present"));
		}
		else {
			UINT32 pte = MEMP_READ32(pde & CPU_PDE_BASEADDR_MASK);
			if (!(pte & CPU_PTE_PRESENT)) {
				TRACEOUT(("page0: not present"));
			}
			else if (pte & CPU_PTE_BASEADDR_MASK) {
				TRACEOUT(("page0: physical address != 0 (pte = %.8x)", pte));
			}
		}
	}
#endif

	switch(adrs) {
		case BIOS_BASE + BIOSOFST_ITF:		// リセット
			bios_itfcall();
			return(1);

		case BIOS_BASE + BIOSOFST_INIT:		// ブート
#if 1		// for RanceII
			bios_memclear();
#endif
			bios_vectorset();
#if 1
			bios0x09_init();
#endif
			bios_reinitbyswitch();
			bios_vectorset();
			bios_screeninit();
			if (((pccore.model & PCMODELMASK) >= PCMODEL_VX) &&
				(pccore.sound & 0x7e)) {
				iocore_out8(0x188, 0x27);
				/* ANDROID-WSS: Mate-X PCM のボードはタイマーの割り込みを有効にしない (NP21/W rev107 と同じ) */
				if ((pccore.sound == SOUNDID_MATE_X_PCM) || (pccore.sound == SOUNDID_PC_9801_86_WSS)) {
					iocore_out8(0x18a, 0x30);
				}
				else {
					iocore_out8(0x18a, 0x3f);
				}
			}
			return(1);

		case BIOS_BASE + BIOSOFST_09:
			CPU_REMCLOCK -= 500;
			bios0x09();
			return(1);

		case BIOS_BASE + BIOSOFST_0c:
			CPU_REMCLOCK -= 500;
			bios0x0c();
			return(1);

		case BIOS_BASE + BIOSOFST_12:
			CPU_REMCLOCK -= 500;
			bios0x12();
			return(1);

		case BIOS_BASE + BIOSOFST_13:
			CPU_REMCLOCK -= 500;
			bios0x13();
			return(1);

		case BIOS_BASE + BIOSOFST_18:
			CPU_REMCLOCK -= 200;
#if defined(__ANDROID__)	/* ANDROID-W98DOS: INT 1Bh と同じ。入口が古い形 (前の版のレジューム) なら I/O は出さない。
							   キー入力を待つ (AH=00h) ときは IP を戻すので、I/O は出さずにもう一度ここへ来る */
			{
				const UINT32 oldEIP = CPU_EIP;
				biosioemu.count = 0;
				biosioemu.active = (mem[BIOS_BASE + BIOSOFST_18 + 1] == 0xee) && (mem[BIOS_BASE + BIOSOFST_18 + 3] == 0xcf);
				bios0x18();
				if (biosioemu.active && (oldEIP == CPU_EIP)) {
					biosioemu_begin();
				}
				biosioemu.active = 0;
			}
#else
			bios0x18();
#endif
			return(1);

#if defined(__ANDROID__)	/* ANDROID-W98DOS */
		case BIOS_BASE + BIOSOFST_18 + 2:
			biosioemu_proc();
			return(1);
#endif

		case BIOS_BASE + BIOSOFST_19:
			CPU_REMCLOCK -= 200;
			bios0x19();
			return(1);

		case BIOS_BASE + BIOSOFST_CMT:
			CPU_REMCLOCK -= 200;
			bios0x1a_cmt();
			return(0);											// return(1);

		case BIOS_BASE + BIOSOFST_PRT:
			CPU_REMCLOCK -= 200;
#if defined(SUPPORT_PCI)	/* ANDROID-PCI: PCI がオンのときだけ (NP2kai と同じ番号) */
			if ((pcidev.enable) && (CPU_AH == 0xb1)) {
				bios0x1a_pci();
				return(1);
			}
			if ((pcidev.enable) && (CPU_AH == 0xb4)) {
				bios0x1a_pcipnp();
				return(1);
			}
#endif
			bios0x1a_prt();
			return(1);

		case BIOS_BASE + BIOSOFST_1b:
			CPU_STI;
			CPU_REMCLOCK -= 200;
#if defined(__ANDROID__)	/* ANDROID-W98IDE: NP2kai と同じ。入口が古い形 (前の版のレジューム) なら I/O は出さない */
			{
				const UINT32 oldEIP = CPU_EIP;
				biosioemu.count = 0;
				biosioemu.active = (mem[BIOS_BASE + BIOSOFST_1b + 1] == 0xee) && (mem[BIOS_BASE + BIOSOFST_1b + 3] == 0xcf);
				bios0x1b();
				if (biosioemu.active && (oldEIP == CPU_EIP)) {
					biosioemu_begin();
				}
				biosioemu.active = 0;
			}
#else
			bios0x1b();
#endif
			return(1);

#if defined(__ANDROID__)	/* ANDROID-W98IDE */
		case BIOS_BASE + BIOSOFST_1b + 2:
			biosioemu_proc();
			return(1);
#endif

		case BIOS_BASE + BIOSOFST_1c:
			CPU_REMCLOCK -= 200;
			bios0x1c();
			return(1);

		case BIOS_BASE + BIOSOFST_1f:
			CPU_REMCLOCK -= 200;
			bios0x1f();
			return(1);

		case BIOS_BASE + BIOSOFST_WAIT:
			CPU_STI;
			return(bios0x1b_wait());								// ver0.78

		case 0xfffe8:					// ブートストラップロード
			CPU_REMCLOCK -= 2000;
			bootseg = bootstrapload();
			if (bootseg) {
				CPU_STI;
				CPU_CS = bootseg;
				CPU_IP = 0x0000;
				return(1);
			}
			return(0);

		case 0xfffec:
			CPU_REMCLOCK -= 2000;
			bootstrapload();
			return(0);
	}

	if ((adrs >= 0xf9950) && (adrs <= 0x0f9990) && (!(adrs & 3))) {
		CPU_REMCLOCK -= 500;
		bios_lio((REG8)((adrs - 0xf9950) >> 2));
	}
	else if (adrs == 0xf9994) {
		if (nevent_iswork(NEVENT_GDCSLAVE)) {
			CPU_IP--;
			CPU_REMCLOCK = -1;
			return(1);
		}
	}
	return(0);
}

