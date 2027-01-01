#include	"compiler.h"

#if defined(SUPPORT_PC9821)

#include	"cpucore.h"
#include	"pccore.h"
#include	"iocore.h"
#if defined(SUPPORT_PCI)
#include	"wab/cirrus_vga_extern.h"
#include	"pci/cbusbridge.h"
#include	"pci/98graphbridge.h"
#endif


// とりあえず config #1 type0固定で…

static void pcidevset10(UINT32 addr, REG8 dat) {

	UINT32	work;

	switch(addr) {
		case 0x000064 + 3:
			pcidev.membankd0 = (UINT8)dat;
			work = CPU_RAM_D000 & 0x03ff;
			if (dat & 0x10) {
				work |= 0x0400;
			}
			if (dat & 0x20) {
				work |= 0x0800;
			}
			if (dat & 0x80) {
				work |= 0xf000;
			}
			CPU_RAM_D000 = (UINT16)work;
			break;
	}
}

static REG8 pcidevget10(UINT32 addr) {

	switch(addr) {
		case 0x000064 + 3:
			return(pcidev.membankd0);
	}
	return(0xff);
}


#if defined(SUPPORT_PCI)
/*
 * ANDROID-PCI: ここから。NP2kai (NP21/W 由来) の io/pcidev.c をもとにした、バス 0 だけの Configuration Mechanism #1。
 * NP2kai と違うところは io/pci/README-ANDROID.txt
 */
#define	PCIDEV_PCMC		0		/* ホストブリッジ */

/* IRQ のルーティングテーブルに書く、PCI で使える IRQ (3・5・6・12) */
#define	PCI_IRQMAP		((1 << 12) | (1 << 6) | (1 << 5) | (1 << 3))

/* devfunc: ビット 7～3 がデバイス、2～0 がファンクション (NP2kai と同じく、ファンクションは区別しない)。
 * size は 1・2・4 で、ofs から 100h を越えるところには書かない */
void pcidev_cfgwrite(UINT devfunc, UINT ofs, UINT size, UINT32 value) {

	PCIDEVICE	dev;
	UINT		num;
	UINT		i;
	UINT8		mask;

	num = (devfunc >> 3) & (PCI_DEVICES_MAX - 1);
	dev = pcidev.devices + num;
	if (!dev->enable) {
		return;
	}
	for (i=0; (i<size) && ((ofs + i) < 0x100); i++) {
		mask = dev->cfgreg8rom[ofs + i];
		dev->cfgreg8[ofs + i] = (UINT8)((dev->cfgreg8[ofs + i] & mask) | ((value >> (i * 8)) & ~mask));
		if (num == PCIDEV_PCMC) {
			pcidevset10(ofs + i, (REG8)((value >> (i * 8)) & 0xff));
		}
	}
	if (dev->regwfn) {
		(*dev->regwfn)(num, (UINT8)(devfunc & 7), (UINT8)ofs, (UINT8)size, value);
	}
}

UINT32 pcidev_cfgread(UINT devfunc, UINT ofs, UINT size) {

	PCIDEVICE	dev;
	UINT32		ret;
	UINT		i;

	dev = pcidev.devices + ((devfunc >> 3) & (PCI_DEVICES_MAX - 1));
	ret = 0;
	for (i=0; i<size; i++) {
		if ((dev->enable) && ((ofs + i) < 0x100)) {
			ret |= (UINT32)dev->cfgreg8[ofs + i] << (i * 8);
		}
		else {
			ret |= (UINT32)0xff << (i * 8);
		}
	}
	return(ret);
}

/* I/O CFCh～CFFh で読み書きできるか (アドレスの最上位ビットが 1、バス 0) */
static BOOL pcidev_isbus0(void) {

	return((pcidev.base & 0x80ff0000) == 0x80000000);
}

static void IOOUTCALL pci_ocf8(UINT port, REG8 dat) {

	pcidev.reg[port & 3] = (UINT8)(((port & 3) == 0) ? (dat & 0xfe) : dat);
}

static REG8 IOINPCALL pci_icf8(UINT port) {

	return(pcidev.reg[port & 3]);
}

static void IOOUTCALL pci_ocfc(UINT port, REG8 dat) {

	if (pcidev_isbus0()) {
		pcidev_cfgwrite((pcidev.base >> 8) & 0xff, (pcidev.base & 0xfc) + (port & 3), 1, dat);
	}
}

static REG8 IOINPCALL pci_icfc(UINT port) {

	if (pcidev_isbus0()) {
		return((REG8)pcidev_cfgread((pcidev.base >> 8) & 0xff, (pcidev.base & 0xfc) + (port & 3), 1));
	}
	return(0xff);
}

/* CPU だけのリセット (Windows の再起動) でも呼ぶ */
void pcidev_basereset(void) {

	if (!pcidev.enable) {
		return;
	}
	pcidev.reg[0] = 0;
	pcidev.reg[1] = 0;
	pcidev.reg[2] = 0;
	pcidev.reg[3] = 0x80;		/* Configuration Mechanism #1 */
}

static void pcidev_pcmc_reset(void) {

	PCIDEVICE	dev;

	/* i82434LX。レジスタの初めの値は NP2kai と同じ */
	static const UINT8 regs[] = {
				0x50, 0x00,		/* ホスト CPU の選択 */
				0x51, 0x01,		/* デターボの周波数 */
				0x52, 0x01,		/* 2 次キャッシュ */
				0x57, 0x01,		/* DRAM の制御 */
				0x60, 0x10,		/* DRAM の境界 */
				0x61, 0x20,		0x62, 0x20,		0x63, 0x20,
				0x64, 0x20,		0x65, 0x20};
	UINT		i;

	dev = pcidev.devices + PCIDEV_PCMC;
	ZeroMemory(dev, sizeof(*dev));
	dev->enable = 1;
	dev->skipirqtbl = 1;
	dev->header.vendorID = 0x8086;
	dev->header.deviceID = 0x04a3;
	dev->header.command = 0x0006;
	dev->header.status = 0x0200;
	dev->header.revisionID = 0x02;
	dev->header.classcode[2] = 0x06;		/* ホストブリッジ */
	for (i=0; i<NELEMENTS(regs); i+=2) {
		dev->cfgreg8[regs[i]] = regs[i + 1];
	}
	dev->headerrom.vendorID = 0xffff;
	dev->headerrom.deviceID = 0xffff;
	dev->headerrom.status = 0xffff;
	dev->headerrom.revisionID = 0xff;
	FillMemory(dev->headerrom.classcode, sizeof(dev->headerrom.classcode), 0xff);
	FillMemory(dev->headerrom.baseaddrregs, sizeof(dev->headerrom.baseaddrregs), 0xff);
	dev->headerrom.expROMbaseaddr = 0xffffffff;
}

/* IRQ のルーティングテーブルを作る (PCI BIOS がゲストに渡す) */
void pcidev_updateRoutingTable(void) {

	PCIIRQENTRY	*ent;
	PCIDEVICE	dev;
	UINT		i;
	UINT		j;

	ZeroMemory(pcidev.irqtbl, sizeof(pcidev.irqtbl));
	pcidev.irqtblcount = 0;
	pcidev.allirqbitmap = 0;
	for (i=1; i<PCI_DEVICES_MAX; i++) {
		dev = pcidev.devices + i;
		ent = pcidev.irqtbl + pcidev.irqtblcount;
		if ((dev->enable) && (!dev->skipirqtbl)) {
			for (j=0; j<4; j++) {
				ent->intr[j].link = (UINT8)((dev->header.interruptpin == (j + 1)) ? dev->header.interruptline : 0);
			}
			ent->slot = dev->slot;
			pcidev.allirqbitmap = PCI_IRQMAP;
		}
		else if ((i >= 12) && (i <= 15)) {		/* 12～15 は PCI スロット */
			for (j=0; j<4; j++) {
				ent->intr[j].link = (UINT8)(((i - 12 + j) & 3) + 1);
			}
			ent->slot = (UINT8)(i - 12 + 1);
		}
		else {
			continue;
		}
		ent->devicenumber = (UINT8)(i << 3);
		for (j=0; j<4; j++) {
			ent->intr[j].irqmap = PCI_IRQMAP;
		}
		pcidev.irqtblcount++;
	}
}

void pcidev_statsave(PCISTAT *stat) {

	UINT	i;

	ZeroMemory(stat, sizeof(*stat));
	stat->base = pcidev.base;
	CopyMemory(stat->reg, pcidev.reg, sizeof(stat->reg));
	for (i=0; i<PCI_DEVICES_MAX; i++) {
		if (pcidev.devices[i].enable) {
			stat->devices |= (UINT32)1 << i;
			CopyMemory(stat->cfgreg[i], pcidev.devices[i].cfgreg8, 0x100);
		}
	}
}

/* I/O を付け直した後 (デバイスが初めの状態で並んだ後) に呼ぶ。今あるデバイスのレジスタだけを戻す */
void pcidev_statload(const PCISTAT *stat) {

	UINT	i;

	pcidev.base = stat->base;
	CopyMemory(pcidev.reg, stat->reg, sizeof(pcidev.reg));
	for (i=0; i<PCI_DEVICES_MAX; i++) {
		if ((pcidev.devices[i].enable) && (stat->devices & ((UINT32)1 << i))) {
			CopyMemory(pcidev.devices[i].cfgreg8, stat->cfgreg[i], 0x100);
		}
	}
	pcidev_updateRoutingTable();
}
/* ANDROID-PCI: ここまで */
#endif


// ----

static void IOOUTCALL pci_o04(UINT port, REG8 dat) {

	UINT32	addr;

	if (pcidev.base & 0x80000000) {
		addr = pcidev.base & 0x00fffffc;
		addr += port & 3;
		pcidevset10(addr, dat);
	}
}

static REG8 IOINPCALL pci_i04(UINT port) {

	UINT32	addr;

	if (pcidev.base & 0x80000000) {
		addr = pcidev.base & 0x00fffffc;
		addr += port & 3;
		return(pcidevget10(addr));
	}
	else {
		return(0xff);
	}
}

void IOOUTCALL pcidev_w32(UINT port, UINT32 value) {

	UINT32	addr;

	if (!(port & 4)) {
		pcidev.base = value;
	}
	else {
#if defined(SUPPORT_PCI)
		if (pcidev.enable) {
			if (pcidev_isbus0()) {
				pcidev_cfgwrite((pcidev.base >> 8) & 0xff, pcidev.base & 0xfc, 4, value);
			}
			return;
		}
#endif
		if (pcidev.base & 0x80000000) {
			addr = pcidev.base & 0x00fffffc;
			pcidevset10(addr + 0, (UINT8)(value >> 0));
			pcidevset10(addr + 1, (UINT8)(value >> 8));
			pcidevset10(addr + 2, (UINT8)(value >> 16));
			pcidevset10(addr + 3, (UINT8)(value >> 24));
		}
	}
}

UINT32 IOOUTCALL pcidev_r32(UINT port) {

	UINT32	ret;
	UINT32	addr;

	ret = (UINT32)-1;
	if (!(port & 4)) {
		ret = pcidev.base;
	}
	else {
#if defined(SUPPORT_PCI)
		if (pcidev.enable) {
			if (pcidev_isbus0()) {
				ret = pcidev_cfgread((pcidev.base >> 8) & 0xff, pcidev.base & 0xfc, 4);
			}
			return(ret);
		}
#endif
		if (pcidev.base & 0x80000000) {
			addr = pcidev.base & 0x00fffffc;
			ret = pcidevget10(addr + 0);
			ret |= (pcidevget10(addr + 1) << 8);
			ret |= (pcidevget10(addr + 2) << 16);
			ret |= (pcidevget10(addr + 3) << 24);
		}
	}
	return(ret);
}

#if defined(SUPPORT_PCI)
BOOL pcidev_cfgenable(const NP2CFG *pConfig) {

	/* usepci の 0xff は「項目がまだ無い」(initload) */
	return((pConfig->usepci == 1) ||
			((pConfig->usegd5430) && (pConfig->gd5430type == CIRRUS_98ID_PCI)));
}
#endif

void pcidev_reset(const NP2CFG *pConfig) {

	ZeroMemory(&pcidev, sizeof(pcidev));
#if defined(SUPPORT_PCI)
	pcidev.enable = (UINT8)pcidev_cfgenable(pConfig);
	if (pcidev.enable) {
		pcidev_basereset();
		pcidev_pcmc_reset();
	}
#endif

	(void)pConfig;
}

void pcidev_bind(void) {

	UINT	i;

#if defined(SUPPORT_PCI)
	if (pcidev.enable) {
		for (i=0; i<4; i++) {
			iocore_attachout(0x0cf8 + i, pci_ocf8);
			iocore_attachinp(0x0cf8 + i, pci_icf8);
			iocore_attachout(0x0cfc + i, pci_ocfc);
			iocore_attachinp(0x0cfc + i, pci_icfc);
		}
		/* CL-GD5446 を選んでいれば、cirrus_vga.c がこの後 (cbuscore_bind) で足す */
		pcidev_cbusbridge_bind();
		pcidev_98graphbridge_bind();
		pcidev_updateRoutingTable();
		return;
	}
#endif
	for (i=0x0cfc; i<0x0d00; i++) {
		iocore_attachout(i, pci_o04);
		iocore_attachinp(i, pci_i04);
	}
}
#endif

