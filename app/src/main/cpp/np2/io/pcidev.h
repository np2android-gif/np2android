
// PC-9821 PCI ブリッジ

#if defined(SUPPORT_PC9821)

#if defined(SUPPORT_PCI)
/*
 * ANDROID-PCI: PCI バス。NP2kai (NP21/W 由来) の io/pcidev.h から、バス 0 の Configuration Mechanism #1 だけを取り込んだ。
 * オンになるのは、np2cfg.usepci がオンのときと、ウィンドウアクセラレータに PCI の CL-GD5446 を選んだとき (pcidev.enable)。
 * オフのときは、下の base・membankd0 だけの元の動きのまま (説明は io/pci/README-ANDROID.txt)
 */
#define	PCI_DEVICES_MAX		32

/* コンフィギュレーションレジスタに書かれた後に呼ばれる */
typedef void (*PCIREGWCB)(UINT32 devNumber, UINT8 funcNumber, UINT8 cfgregOffset, UINT8 sizeinbytes, UINT32 value);

#pragma pack(push, 1)
/* PCI IRQ ルーティングテーブルの 1 件 (16 バイト。PCI BIOS がゲストに渡す形) */
typedef struct {
	UINT8	busnumber;
	UINT8	devicenumber;
	struct {
		UINT8	link;
		UINT16	irqmap;
	} intr[4];					/* INT#A～INT#D */
	UINT8	slot;
	UINT8	reserved;
} PCIIRQENTRY;

/* Type 00h Configuration Space Header (すべてリトルエンディアン) */
typedef struct {
	UINT16	vendorID;
	UINT16	deviceID;
	UINT16	command;
	UINT16	status;
	UINT8	revisionID;
	UINT8	classcode[3];
	UINT8	cachelinesize;
	UINT8	latencytimer;
	UINT8	headertype;
	UINT8	BIST;
	UINT32	baseaddrregs[6];
	UINT32	cardbusCISptr;
	UINT16	subsysventorID;
	UINT16	subsysID;
	UINT32	expROMbaseaddr;
	UINT8	capsptr;
	UINT8	reserved1[3];
	UINT32	reserved2;
	UINT8	interruptline;
	UINT8	interruptpin;
	UINT8	min_gnt;
	UINT8	max_lat;
} _PCICSH, *PCICSH;
#pragma pack(pop)

typedef struct {
	UINT8		enable;
	UINT8		slot;			/* PCI スロットの番号 (0 は内蔵) */
	UINT8		skipirqtbl;		/* 0 でなければ IRQ のルーティングテーブルに載せない */
	PCIREGWCB	regwfn;
	union {
		UINT8	cfgreg8[0x100];
		_PCICSH	header;
	};
	union {						/* 1 のビットは読み出し専用 */
		UINT8	cfgreg8rom[0x100];
		_PCICSH	headerrom;
	};
} _PCIDEVICE, *PCIDEVICE;

/* ステートの "PCI" の節の中身 (オンのときだけ書く) */
typedef struct {
	UINT32	base;
	UINT8	reg[4];
	UINT32	devices;			/* あるデバイスのビット */
	UINT8	cfgreg[PCI_DEVICES_MAX][0x100];
} PCISTAT;
#endif

typedef struct {
	UINT32	base;

	UINT8	membankd0;
#if defined(SUPPORT_PCI)
	UINT8	enable;
	UINT8	reg[4];				/* I/O CF8h～CFBh の 8 ビット */
	_PCIDEVICE	devices[PCI_DEVICES_MAX];
	PCIIRQENTRY	irqtbl[PCI_DEVICES_MAX];
	UINT16	irqtblcount;
	UINT16	allirqbitmap;
#endif
} _PCIDEV, *PCIDEV;


#ifdef __cplusplus
extern "C" {
#endif

void IOOUTCALL pcidev_w32(UINT port, UINT32 value);
UINT32 IOOUTCALL pcidev_r32(UINT port);

void pcidev_reset(const NP2CFG *pConfig);
void pcidev_bind(void);

#if defined(SUPPORT_PCI)
BOOL pcidev_cfgenable(const NP2CFG *pConfig);		/* 設定では PCI バスがオンか (1/0) */
void pcidev_cfgwrite(UINT devfunc, UINT ofs, UINT size, UINT32 value);
UINT32 pcidev_cfgread(UINT devfunc, UINT ofs, UINT size);
void pcidev_basereset(void);
void pcidev_updateRoutingTable(void);
void pcidev_statsave(PCISTAT *stat);
void pcidev_statload(const PCISTAT *stat);
#endif

#ifdef __cplusplus
}
#endif

#endif

