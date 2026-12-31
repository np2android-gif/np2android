#include	"compiler.h"
#include	"cpucore.h"
#include	"pccore.h"
#include	"iocore.h"
#include	"bios.h"


// ---- CMT

void bios0x1a_cmt(void) {

	if (CPU_AH == 0x04) {
		CPU_AH = 0x02;
	}
	else {
		CPU_AH = 0x00;
	}
}


// ---- Printer

static void printerbios_11(void) {

	if (iocore_inp8(0x42) & 0x04) {				// busy?
		CPU_AH = 0x01;
		iocore_out8(0x40, CPU_AL);
#if 0
		iocore_out8(0x46, 0x0e);
		iocore_out8(0x46, 0x0f);
#endif
	}
	else {
		CPU_AH = 0x02;
	}
}

void bios0x1a_prt(void) {

	switch(CPU_AH & 0x0f) {
		case 0x00:
			if (CPU_AH == 0x30) {
				if (CPU_CX) {
					do {
						CPU_AL = MEMR_READ8(CPU_ES, CPU_BX);
						printerbios_11();
						if (CPU_AH & 0x02) {
							CPU_AH = 0x02;
							return;
						}
						CPU_BX++;
					} while(--CPU_CX);
					CPU_AH = 0x00;
				}
				else {
					CPU_AH = 0x02;
				}
			}
			else {
				iocore_out8(0x37, 0x0d);				// printer f/f
				iocore_out8(0x46, 0x82);				// reset
				iocore_out8(0x46, 0x0f);				// PSTB inactive
				iocore_out8(0x37, 0x0c);				// printer f/f
				CPU_AH = (iocore_inp8(0x42) >> 2) & 1;
			}
			break;

		case 0x01:
			printerbios_11();
			break;

		case 0x02:
			CPU_AH = (iocore_inp8(0x42) >> 2) & 1;
			break;

		default:
			CPU_AH = 0x00;
			break;
	}
}


#if defined(SUPPORT_PCI)
/*
 * ANDROID-PCI: PCI BIOS (INT 1Ah AH=B1h・B4h、INT 1Fh AH=CCh)。NP2kai (NP21/W 由来) の bios1a.c の
 * 16 ビットの部分から作った。BIOS32 は入れていない。NP2kai と違うところは io/pci/README-ANDROID.txt
 */
enum {
	PCIBIOS_SUCCESSFUL				= 0x00,
	PCIBIOS_UNSUPPORTED_FUNCTION	= 0x81,
	PCIBIOS_DEVICE_NOT_FOUND		= 0x86,
	PCIBIOS_BAD_REGISTER_NUMBER		= 0x87,
	PCIBIOS_SET_FAILED				= 0x88,
	PCIBIOS_BUFFER_TOO_SMALL		= 0x89
};

static void pcibios_ret(REG8 status) {

	CPU_AH = (UINT8)status;
	if (status == PCIBIOS_SUCCESSFUL) {
		CPU_FLAGL &= ~C_FLAG;
	}
	else {
		CPU_FLAGL |= C_FLAG;
	}
}

/* 02h: デバイス ID (CX)・ベンダー ID (DX)、03h: クラスコード (ECX)。SI 番目を探す */
static void pcibios_find(BOOL byclass) {

	PCIDEVICE	dev;
	UINT		idx;
	UINT		i;
	BOOL		hit;

	idx = CPU_SI;
	for (i=0; i<PCI_DEVICES_MAX; i++) {
		dev = pcidev.devices + i;
		if (!dev->enable) {
			continue;
		}
		if (byclass) {
			hit = ((LOADINTELDWORD(dev->cfgreg8 + 8) >> 8) == (CPU_ECX & 0xffffff));
		}
		else {
			hit = ((dev->header.deviceID == CPU_CX) && (dev->header.vendorID == CPU_DX));
		}
		if ((hit) && (idx-- == 0)) {
			CPU_BH = 0;
			CPU_BL = (UINT8)(i << 3);
			pcibios_ret(PCIBIOS_SUCCESSFUL);
			return;
		}
	}
	pcibios_ret(PCIBIOS_DEVICE_NOT_FOUND);
}

/* 08h〜0Ah: 読む、0Bh〜0Dh: 書く (BH: バス、BL: デバイスとファンクション、DI: レジスタ、CL・CX・ECX: 値) */
static void pcibios_config(BOOL write, UINT size) {

	UINT32	value;
	BOOL	exist;

	if ((CPU_DI > 0xff) || (CPU_DI & (size - 1))) {
		pcibios_ret(PCIBIOS_BAD_REGISTER_NUMBER);
		return;
	}
	exist = ((CPU_BH == 0) && (pcidev.devices[CPU_BL >> 3].enable));
	if (write) {
		if (!exist) {
			pcibios_ret(PCIBIOS_DEVICE_NOT_FOUND);
			return;
		}
		pcidev_cfgwrite(CPU_BL, CPU_DI, size, CPU_ECX);
	}
	else {
		value = (exist) ? pcidev_cfgread(CPU_BL, CPU_DI, size) : 0xffffffff;
		if (size == 1) {
			CPU_CL = (UINT8)value;
		}
		else if (size == 2) {
			CPU_CX = (UINT16)value;
		}
		else {
			CPU_ECX = value;
		}
	}
	pcibios_ret(PCIBIOS_SUCCESSFUL);
}

/* 0Eh: IRQ のルーティングテーブル。ES:DI は {長さ (2 バイト), 書き先 (オフセット, セグメント)} */
static void pcibios_irqtable(void) {

	UINT	size;
	UINT	bufsize;
	UINT	off;
	UINT	seg;

	if (CPU_BX != 0) {
		pcibios_ret(PCIBIOS_UNSUPPORTED_FUNCTION);
		return;
	}
	size = pcidev.irqtblcount * sizeof(PCIIRQENTRY);
	bufsize = MEMR_READ16(CPU_ES, CPU_DI);
	off = MEMR_READ16(CPU_ES, CPU_DI + 2);
	seg = MEMR_READ16(CPU_ES, CPU_DI + 4);
	MEMR_WRITE16(CPU_ES, CPU_DI, (REG16)size);
	if (bufsize < size) {
		pcibios_ret(PCIBIOS_BUFFER_TOO_SMALL);
		return;
	}
	MEMR_WRITES(seg, off, pcidev.irqtbl, size);
	CPU_BX = pcidev.allirqbitmap;
	pcibios_ret(PCIBIOS_SUCCESSFUL);
}

void bios0x1a_pci_part(void) {

	switch(CPU_AL) {
		case 0x01:			/* あるか。保護モードの入口は無く、EDI は変えない (NP2kai と同じ) */
		case 0x81:
			CPU_EDX = 0x20494350;		/* "PCI " */
			CPU_AL = 0x01;				/* Configuration Mechanism #1 */
			CPU_BX = 0x0200;			/* 2.0 */
			CPU_CL = 0;					/* 最後のバスの番号 */
			pcibios_ret(PCIBIOS_SUCCESSFUL);
			break;

		case 0x02:
		case 0x82:
			pcibios_find(FALSE);
			break;

		case 0x03:
		case 0x83:
			pcibios_find(TRUE);
			break;

		case 0x08:
		case 0x88:
			pcibios_config(FALSE, 1);
			break;

		case 0x09:
		case 0x89:
			pcibios_config(FALSE, 2);
			break;

		case 0x0a:
		case 0x8a:
			pcibios_config(FALSE, 4);
			break;

		case 0x0b:
		case 0x8b:
			pcibios_config(TRUE, 1);
			break;

		case 0x0c:
		case 0x8c:
			pcibios_config(TRUE, 2);
			break;

		case 0x0d:
		case 0x8d:
			pcibios_config(TRUE, 4);
			break;

		case 0x0e:
		case 0x8e:
			pcibios_irqtable();
			break;

		case 0x0f:			/* IRQ の割り当ては変えられない */
		case 0x8f:
			pcibios_ret(PCIBIOS_SET_FAILED);
			break;

		default:
			pcibios_ret(PCIBIOS_UNSUPPORTED_FUNCTION);
			break;
	}
}

/* np2 の BIOS の INT 1Ah の入口は DX をスタックに積み、出口で戻す (biosfd80.res)。呼んだ人の DX は SS:SP+2 にある。
 * CF は、NP2kai と同じく呼んだ人のフラグには戻らない (AH で判定できる) */
void bios0x1a_pci(void) {

	UINT16	dx;

	dx = CPU_DX;
	CPU_DX = cpu_vmemoryread_w(CPU_SS_INDEX, CPU_SP + 2);
	bios0x1a_pci_part();
	cpu_vmemorywrite_w(CPU_SS_INDEX, CPU_SP + 2, CPU_DX);
	CPU_DX = dx;
}

/* AH=B4h: Intel Plug-and-Play AUTO-CONFIGURATION (ACFG) */
void bios0x1a_pcipnp(void) {

	UINT16	dx;

	dx = CPU_DX;
	CPU_DX = cpu_vmemoryread_w(CPU_SS_INDEX, CPU_SP + 2);
	switch(CPU_AL & 0x7f) {
		case 0x00:
			CPU_AX = 0;
			CPU_EDX = 0x47464341;		/* "ACFG" */
			CPU_BX = 0x0208;			/* 2.8 */
			CPU_CX = 0x0002;
			CPU_SI = 0x001f;
			CPU_FLAGL &= ~C_FLAG;
			break;

		case 0x06:
			pcibios_irqtable();
			break;

		default:
			pcibios_ret(PCIBIOS_UNSUPPORTED_FUNCTION);
			break;
	}
	cpu_vmemorywrite_w(CPU_SS_INDEX, CPU_SP + 2, CPU_DX);
	CPU_DX = dx;
}
#endif
