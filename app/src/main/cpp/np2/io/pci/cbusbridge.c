/*
 * ANDROID-PCI: PC-9821 の PCI - C バスブリッジ (NP2kai の io/pci/cbusbridge.c から。60h〜63h のほかは値も同じ)。
 * コンフィギュレーションレジスタが見えるだけで、書いても動きは変わらない
 */

#include	"compiler.h"

#if defined(SUPPORT_PCI)

#include	"cpucore.h"
#include	"pccore.h"
#include	"iocore.h"
#include	"pci/cbusbridge.h"

#define	PCIDEV_CBUSBRIDGE	6

void pcidev_cbusbridge_bind(void) {

	PCIDEVICE	dev;

	static const UINT8 regs40[] = {
				0x10, 0x00, 0xef, 0x00, 0xfa, 0xff, 0xfb, 0xff,		/* 40h */
				0xfe, 0xff, 0xfe, 0xff, 0xff, 0xff, 0x00, 0x00,
				0x00, 0x01, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00,		/* 50h */
				0x00, 0x09, 0x0a, 0x0b, 0x00, 0x0d, 0x00, 0x00,
				0x80, 0x80, 0x80, 0x80};							/* 60h: INT#A〜D の IRQ (80h = 使わない) */

	dev = pcidev.devices + PCIDEV_CBUSBRIDGE;
	ZeroMemory(dev, sizeof(*dev));
	dev->enable = 1;
	dev->skipirqtbl = 1;
	dev->header.vendorID = 0x1033;
	dev->header.deviceID = 0x0001;
	dev->header.command = 0x010f;
	dev->header.status = 0x0200;
	dev->header.revisionID = 0x01;
	dev->header.classcode[1] = 0x80;		/* そのほかのブリッジ */
	dev->header.classcode[2] = 0x06;
	CopyMemory(dev->cfgreg8 + 0x40, regs40, sizeof(regs40));
	FillMemory(dev->cfgreg8rom, 0x44, 0xff);
}

#endif

