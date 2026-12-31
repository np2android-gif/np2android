/*
 * ANDROID-PCI: PC-9821 の PCI - 98 グラフィックバスブリッジ (NP2kai の io/pci/98graphbridge.c から。値は同じ)。
 * コンフィギュレーションレジスタが見えるだけで、書いても動きは変わらない
 */

#include	"compiler.h"

#if defined(SUPPORT_PCI)

#include	"cpucore.h"
#include	"pccore.h"
#include	"iocore.h"
#include	"pci/98graphbridge.h"

#define	PCIDEV_98GRAPHBRIDGE	7

void pcidev_98graphbridge_bind(void) {

	PCIDEVICE	dev;

	dev = pcidev.devices + PCIDEV_98GRAPHBRIDGE;
	ZeroMemory(dev, sizeof(*dev));
	dev->enable = 1;
	dev->skipirqtbl = 1;
	dev->header.vendorID = 0x1033;
	dev->header.deviceID = 0x0009;
	dev->header.command = 0x0003;
	dev->header.status = 0x0280;
	dev->header.revisionID = 0x01;
	dev->header.classcode[1] = 0x80;		/* そのほかの表示装置 */
	dev->header.classcode[2] = 0x03;
	FillMemory(dev->cfgreg8rom, 0x44, 0xff);
}

#endif

