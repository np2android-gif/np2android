#include	"compiler.h"

#ifndef NP2_MEMORY_ASM

#include	"cpucore.h"
#include	"pccore.h"
#include	"iocore.h"
#include	"memtram.h"
#include	"memvram.h"
#include	"memegc.h"
#if defined(SUPPORT_PC9821)
#include	"memvga.h"
#endif
#include	"memems.h"
#include	"memepp.h"
#include	"vram.h"
#include	"font/font.h"
#if defined(SUPPORT_CL_GD5430)
#include	"wab/cirrus_vga_extern.h"	/* ANDROID-WAB */
#endif


	UINT8	mem[0x200000];


typedef void (MEMCALL * MEM8WRITE)(UINT32 address, REG8 value);
typedef REG8 (MEMCALL * MEM8READ)(UINT32 address);
typedef void (MEMCALL * MEM16WRITE)(UINT32 address, REG16 value);
typedef REG16 (MEMCALL * MEM16READ)(UINT32 address);


// ---- MAIN

static REG8 MEMCALL memmain_rd8(UINT32 address) {

	return(mem[address]);
}

static REG16 MEMCALL memmain_rd16(UINT32 address) {

const UINT8	*ptr;

	ptr = mem + address;
	return(LOADINTELWORD(ptr));
}

static void MEMCALL memmain_wr8(UINT32 address, REG8 value) {

	mem[address] = (UINT8)value;
}

static void MEMCALL memmain_wr16(UINT32 address, REG16 value) {

	UINT8	*ptr;

	ptr = mem + address;
	STOREINTELWORD(ptr, value);
}


// ---- N/C

static REG8 MEMCALL memnc_rd8(UINT32 address) {

	(void)address;
	return(0xff);
}

static REG16 MEMCALL memnc_rd16(UINT32 address) {

	(void)address;
	return(0xffff);
}

static void MEMCALL memnc_wr8(UINT32 address, REG8 value) {

	(void)address;
	(void)value;
}

static void MEMCALL memnc_wr16(UINT32 address, REG16 value) {

	(void)address;
	(void)value;
}


// ---- memory 000000-0ffffff + 64KB

typedef struct {
	MEM8READ	rd8[0x22];
	MEM8WRITE	wr8[0x22];
	MEM16READ	rd16[0x22];
	MEM16WRITE	wr16[0x22];
} MEMFN0;

typedef struct {
	MEM8READ	brd8;		// E8000-F7FFF byte read
	MEM8READ	ird8;		// F8000-FFFFF byte read
	MEM8WRITE	bwr8;		// E8000-FFFFF byte write
	MEM16READ	brd16;		// E8000-F7FFF word read
	MEM16READ	ird16;		// F8000-FFFFF word read
	MEM16WRITE	bwr16;		// F8000-FFFFF word write
} MMAPTBL;

typedef struct {
	MEM8READ	rd8;
	MEM8WRITE	wr8;
	MEM16READ	rd16;
	MEM16WRITE	wr16;
} VACCTBL;

static MEMFN0 memfn0 = {
	   {memmain_rd8,	memmain_rd8,	memmain_rd8,	memmain_rd8,	// 00
		memmain_rd8,	memmain_rd8,	memmain_rd8,	memmain_rd8,	// 20
		memmain_rd8,	memmain_rd8,	memmain_rd8,	memmain_rd8,	// 40
		memmain_rd8,	memmain_rd8,	memmain_rd8,	memmain_rd8,	// 60
		memmain_rd8,	memmain_rd8,	memmain_rd8,	memmain_rd8,	// 80
		memtram_rd8,	memvram0_rd8,	memvram0_rd8,	memvram0_rd8,	// a0
		memems_rd8,		memems_rd8,		memmain_rd8,	memmain_rd8,	// c0
		memvram0_rd8,	memmain_rd8,	memmain_rd8,	memf800_rd8,	// e0
		memmain_rd8,	memmain_rd8},

	   {memmain_wr8,	memmain_wr8,	memmain_wr8,	memmain_wr8,	// 00
		memmain_wr8,	memmain_wr8,	memmain_wr8,	memmain_wr8,	// 20
		memmain_wr8,	memmain_wr8,	memmain_wr8,	memmain_wr8,	// 40
		memmain_wr8,	memmain_wr8,	memmain_wr8,	memmain_wr8,	// 60
		memmain_wr8,	memmain_wr8,	memmain_wr8,	memmain_wr8,	// 80
		memtram_wr8,	memvram0_wr8,	memvram0_wr8,	memvram0_wr8,	// a0
		memems_wr8,		memems_wr8,		memd000_wr8,	memd000_wr8,	// c0
		memvram0_wr8,	memnc_wr8,		memnc_wr8,		memnc_wr8,		// e0
		memmain_wr8,	memmain_wr8},

	   {memmain_rd16,	memmain_rd16,	memmain_rd16,	memmain_rd16,	// 00
		memmain_rd16,	memmain_rd16,	memmain_rd16,	memmain_rd16,	// 20
		memmain_rd16,	memmain_rd16,	memmain_rd16,	memmain_rd16,	// 40
		memmain_rd16,	memmain_rd16,	memmain_rd16,	memmain_rd16,	// 60
		memmain_rd16,	memmain_rd16,	memmain_rd16,	memmain_rd16,	// 80
		memtram_rd16,	memvram0_rd16,	memvram0_rd16,	memvram0_rd16,	// a0
		memems_rd16,	memems_rd16,	memmain_rd16,	memmain_rd16,	// c0
		memvram0_rd16,	memmain_rd16,	memmain_rd16,	memf800_rd16,	// e0
		memmain_rd16,	memmain_rd16},

	   {memmain_wr16,	memmain_wr16,	memmain_wr16,	memmain_wr16,	// 00
		memmain_wr16,	memmain_wr16,	memmain_wr16,	memmain_wr16,	// 20
		memmain_wr16,	memmain_wr16,	memmain_wr16,	memmain_wr16,	// 40
		memmain_wr16,	memmain_wr16,	memmain_wr16,	memmain_wr16,	// 60
		memmain_wr16,	memmain_wr16,	memmain_wr16,	memmain_wr16,	// 80
		memtram_wr16,	memvram0_wr16,	memvram0_wr16,	memvram0_wr16,	// a0
		memems_wr16,	memems_wr16,	memd000_wr16,	memd000_wr16,	// c0
		memvram0_wr16,	memnc_wr16,		memnc_wr16,		memnc_wr16,		// e0
		memmain_wr16,	memmain_wr16}};

static const MMAPTBL mmaptbl[2] = {
		   {memmain_rd8,	memf800_rd8,	memnc_wr8,
			memmain_rd16,	memf800_rd16,	memnc_wr16},
		   {memf800_rd8,	memf800_rd8,	memepson_wr8,
			memf800_rd16,	memf800_rd16,	memepson_wr16}};

static const VACCTBL vacctbl[0x10] = {
		{memvram0_rd8,	memvram0_wr8,	memvram0_rd16,	memvram0_wr16},	// 00
		{memvram1_rd8,	memvram1_wr8,	memvram1_rd16,	memvram1_wr16},
		{memvram0_rd8,	memvram0_wr8,	memvram0_rd16,	memvram0_wr16},
		{memvram1_rd8,	memvram1_wr8,	memvram1_rd16,	memvram1_wr16},
		{memvram0_rd8,	memvram0_wr8,	memvram0_rd16,	memvram0_wr16},	// 40
		{memvram1_rd8,	memvram1_wr8,	memvram1_rd16,	memvram1_wr16},
		{memvram0_rd8,	memvram0_wr8,	memvram0_rd16,	memvram0_wr16},
		{memvram1_rd8,	memvram1_wr8,	memvram1_rd16,	memvram1_wr16},
		{memtcr0_rd8,	memtdw0_wr8,	memtcr0_rd16,	memtdw0_wr16},	// 80
		{memtcr1_rd8,	memtdw1_wr8,	memtcr1_rd16,	memtdw1_wr16},
		{memegc_rd8,	memegc_wr8,		memegc_rd16,	memegc_wr16},
		{memegc_rd8,	memegc_wr8,		memegc_rd16,	memegc_wr16},
		{memvram0_rd8,	memrmw0_wr8,	memvram0_rd16,	memrmw0_wr16},	// c0
		{memvram1_rd8,	memrmw1_wr8,	memvram1_rd16,	memrmw1_wr16},
		{memegc_rd8,	memegc_wr8,		memegc_rd16,	memegc_wr16},
		{memegc_rd8,	memegc_wr8,		memegc_rd16,	memegc_wr16}};


void MEMCALL memm_arch(UINT type) {

const MMAPTBL	*mm;

	mm = mmaptbl + (type & 1);

	memfn0.rd8[0xe8000 >> 15] = mm->brd8;
	memfn0.rd8[0xf0000 >> 15] = mm->brd8;
	memfn0.rd8[0xf8000 >> 15] = mm->ird8;
	memfn0.wr8[0xe8000 >> 15] = mm->bwr8;
	memfn0.wr8[0xf0000 >> 15] = mm->bwr8;
	memfn0.wr8[0xf8000 >> 15] = mm->bwr8;

	memfn0.rd16[0xe8000 >> 15] = mm->brd16;
	memfn0.rd16[0xf0000 >> 15] = mm->brd16;
	memfn0.rd16[0xf8000 >> 15] = mm->ird16;
	memfn0.wr16[0xe8000 >> 15] = mm->bwr16;
	memfn0.wr16[0xf0000 >> 15] = mm->bwr16;
	memfn0.wr16[0xf8000 >> 15] = mm->bwr16;
}

void MEMCALL memm_vram(UINT func) {

const VACCTBL	*vacc;

#if defined(SUPPORT_PC9821)
	if (!(func & 0x20)) {
#endif	// defined(SUPPORT_PC9821)
		vacc = vacctbl + (func & 0x0f);

		memfn0.rd8[0xa8000 >> 15] = vacc->rd8;
		memfn0.rd8[0xb0000 >> 15] = vacc->rd8;
		memfn0.rd8[0xb8000 >> 15] = vacc->rd8;
		memfn0.rd8[0xe0000 >> 15] = vacc->rd8;

		memfn0.wr8[0xa8000 >> 15] = vacc->wr8;
		memfn0.wr8[0xb0000 >> 15] = vacc->wr8;
		memfn0.wr8[0xb8000 >> 15] = vacc->wr8;
		memfn0.wr8[0xe0000 >> 15] = vacc->wr8;

		memfn0.rd16[0xa8000 >> 15] = vacc->rd16;
		memfn0.rd16[0xb0000 >> 15] = vacc->rd16;
		memfn0.rd16[0xb8000 >> 15] = vacc->rd16;
		memfn0.rd16[0xe0000 >> 15] = vacc->rd16;

		memfn0.wr16[0xa8000 >> 15] = vacc->wr16;
		memfn0.wr16[0xb0000 >> 15] = vacc->wr16;
		memfn0.wr16[0xb8000 >> 15] = vacc->wr16;
		memfn0.wr16[0xe0000 >> 15] = vacc->wr16;

		if (!(func & (1 << VOPBIT_ANALOG))) {					// digital
			memfn0.rd8[0xe0000 >> 15] = memnc_rd8;
			memfn0.wr8[0xe0000 >> 15] = memnc_wr8;
			memfn0.rd16[0xe0000 >> 15] = memnc_rd16;
			memfn0.wr16[0xe0000 >> 15] = memnc_wr16;
		}
#if defined(SUPPORT_PC9821)
	}
	else {
		memfn0.rd8[0xa8000 >> 15] = memvga0_rd8;
		memfn0.rd8[0xb0000 >> 15] = memvga1_rd8;
		memfn0.rd8[0xb8000 >> 15] = memnc_rd8;
		memfn0.rd8[0xe0000 >> 15] = memvgaio_rd8;

		memfn0.wr8[0xa8000 >> 15] = memvga0_wr8;
		memfn0.wr8[0xb0000 >> 15] = memvga1_wr8;
		memfn0.wr8[0xb8000 >> 15] = memnc_wr8;
		memfn0.wr8[0xe0000 >> 15] = memvgaio_wr8;

		memfn0.rd16[0xa8000 >> 15] = memvga0_rd16;
		memfn0.rd16[0xb0000 >> 15] = memvga1_rd16;
		memfn0.rd16[0xb8000 >> 15] = memnc_rd16;
		memfn0.rd16[0xe0000 >> 15] = memvgaio_rd16;

		memfn0.wr16[0xa8000 >> 15] = memvga0_wr16;
		memfn0.wr16[0xb0000 >> 15] = memvga1_wr16;
		memfn0.wr16[0xb8000 >> 15] = memnc_wr16;
		memfn0.wr16[0xe0000 >> 15] = memvgaio_wr16;
	}
#endif	// defined(SUPPORT_PC9821)
}


// ---- memory f00000-fffffff

typedef struct {
	MEM8READ	rd8[8];
	MEM8WRITE	wr8[8];
	MEM16READ	rd16[8];
	MEM16WRITE	wr16[8];
} MEMFNF;


static REG8 MEMCALL memsys_rd8(UINT32 address) {

	address -= 0xf00000;
	return(memfn0.rd8[address >> 15](address));
}

static REG16 MEMCALL memsys_rd16(UINT32 address) {

	address -= 0xf00000;
	return(memfn0.rd16[address >> 15](address));
}

static void MEMCALL memsys_wr8(UINT32 address, REG8 value) {

	address -= 0xf00000;
	memfn0.wr8[address >> 15](address, value);
}

static void MEMCALL memsys_wr16(UINT32 address, REG16 value) {

	address -= 0xf00000;
	memfn0.wr16[address >> 15](address, value);
}

#if defined(SUPPORT_PC9821)
static const MEMFNF memfnf = {
	   {memvgaf_rd8,	memvgaf_rd8,	memvgaf_rd8,	memvgaf_rd8,
		memnc_rd8,		memsys_rd8,		memsys_rd8,		memsys_rd8},
	   {memvgaf_wr8,	memvgaf_wr8,	memvgaf_wr8,	memvgaf_wr8,
		memnc_wr8,		memsys_wr8,		memsys_wr8,		memsys_wr8},

	   {memvgaf_rd16,	memvgaf_rd16,	memvgaf_rd16,	memvgaf_rd16,
		memnc_rd16,		memsys_rd16,	memsys_rd16,	memsys_rd16},
	   {memvgaf_wr16,	memvgaf_wr16,	memvgaf_wr16,	memvgaf_wr16,
		memnc_wr16,		memsys_wr16,	memsys_wr16,	memsys_wr16}};
#else
static const MEMFNF memfnf = {
	   {memnc_rd8,		memnc_rd8,		memnc_rd8,		memnc_rd8,
		memnc_rd8,		memsys_rd8,		memsys_rd8,		memsys_rd8},
	   {memnc_wr8,		memnc_wr8,		memnc_wr8,		memnc_wr8,
		memnc_wr8,		memsys_wr8,		memsys_wr8,		memsys_wr8},

	   {memnc_rd16,		memnc_rd16,		memnc_rd16,		memnc_rd16,
		memnc_rd16,		memsys_rd16,	memsys_rd16,	memsys_rd16},
	   {memnc_wr16,		memnc_wr16,		memnc_wr16,		memnc_wr16,
		memnc_wr16,		memsys_wr16,	memsys_wr16,	memsys_wr16}};
#endif



/* ANDROID-WAB: 拡張メモリ (16MB 未満) を直接読み書きする近道の上限 */
#if defined(SUPPORT_CL_GD5430)
#define	MEMP_EXTFASTLIMIT16	CPU_EXTFASTLIMIT16
#else
#define	MEMP_EXTFASTLIMIT16	CPU_EXTLIMIT16
#endif

#if defined(SUPPORT_CL_GD5430)
/* ANDROID-WAB: NP21/W の memp_mmio_range_add・memp_mmio_range_remove の代わり。
 * ウィンドウアクセラレータの窓 (cirrus_vga.c が登録する) を覚えておき、拡張メモリを直接読み書きする近道の上限
 * (CPU_EXTFASTLIMIT16・CPU_EXTFASTLIMIT) を、窓の始まりより下にする。近道は、窓にかからないところだけになる。
 * オフのときは何も登録されず、上限は CPU_EXTLIMIT16・CPU_EXTLIMIT と同じ (ウィンドウアクセラレータを入れる前と同じ速さ) */
#define MEMP_MMIO_MAX	32

typedef struct {
	UINT32	address;
	UINT32	leng;
} MEMP_MMIO;

static MEMP_MMIO	memp_mmio[MEMP_MMIO_MAX];
static UINT			memp_mmio_count;
static UINT			memp_mmio_overflow;

UINT8	memp_hmadirect = 1;		/* ANDROID-FAST: HMA (100000〜10FFFF) に窓がかかっていないとき 1 */

void memp_update_extfastlimit(void) {

	UINT32	limit16;
	UINT32	limit4g;
	UINT64	end;
	UINT	i;

	limit16 = CPU_EXTLIMIT16;
	limit4g = CPU_EXTLIMIT;
	memp_hmadirect = !memp_mmio_overflow;
	if (memp_mmio_overflow) {
		/* 覚えきれなかったときは近道を使わない */
		if (limit16 > USE_HIMEM) {
			limit16 = USE_HIMEM;
		}
		if (limit4g > 0x01000000) {
			limit4g = 0x01000000;
		}
	}
	for (i = 0; i < memp_mmio_count; i++) {
		end = (UINT64)memp_mmio[i].address + memp_mmio[i].leng;
		if ((end > 0x100000) && (memp_mmio[i].address < USE_HIMEM)) {
			memp_hmadirect = 0;
		}
		if ((end > USE_HIMEM) && (memp_mmio[i].address < limit16)) {
			limit16 = (memp_mmio[i].address > USE_HIMEM) ? memp_mmio[i].address : USE_HIMEM;
		}
		if ((end > 0x01000000) && (memp_mmio[i].address < limit4g)) {
			limit4g = (memp_mmio[i].address > 0x01000000) ? memp_mmio[i].address : 0x01000000;
		}
	}
	CPU_EXTFASTLIMIT16 = limit16;
	CPU_EXTFASTLIMIT = limit4g;
#if defined(IA32_TLB_HOSTPTR)
	tlb_drop_hostptr();		/* ANDROID-TLB: 窓が動いたので、覚えた場所を忘れる */
#endif
}

void MEMCALL memp_mmio_range_add(UINT32 address, UINT32 leng) {

	if (!leng) {
		return;
	}
	if (memp_mmio_count < MEMP_MMIO_MAX) {
		memp_mmio[memp_mmio_count].address = address;
		memp_mmio[memp_mmio_count].leng = leng;
		memp_mmio_count++;
	}
	else {
		memp_mmio_overflow++;
	}
	memp_update_extfastlimit();
}

void MEMCALL memp_mmio_range_remove(UINT32 address, UINT32 leng) {

	UINT	i;

	if (!leng) {
		return;
	}
	for (i = 0; i < memp_mmio_count; i++) {
		if ((memp_mmio[i].address == address) && (memp_mmio[i].leng == leng)) {
			break;
		}
	}
	if (i < memp_mmio_count) {
		memp_mmio_count--;
		memp_mmio[i] = memp_mmio[memp_mmio_count];
	}
	else if (memp_mmio_overflow) {
		memp_mmio_overflow--;
	}
	if (!memp_mmio_count) {
		memp_mmio_overflow = 0;
	}
	memp_update_extfastlimit();
}
#endif

#if defined(SUPPORT_CL_GD5430)
/* ANDROID-WAB: NP21/W の memp_read8・16、memp_write8・16 に入っているウィンドウアクセラレータの分かれ目を、
 * ここに関数として外に出した (中身は NP21/W と同じ)。読む関数は、当たったときは値 (0 以上)、当たらなかったときは -1 を、
 * 書く関数は、当たって元の書き込みをしないときは 1 を返す。
 * 元の memp_read8 などは memp_read8_main などにし、その後ろに置いた memp_read8 などが速い経路を受け持つ。
 * メイン メモリと拡張メモリ (近道の上限 CPU_EXTFASTLIMIT16・CPU_EXTFASTLIMIT の下) は、元と同じ命令で読み書きし、
 * オンかどうかは見ない (窓がかかるところは、上限が窓の始まりまで下がっている)。オンかどうかは、
 * 0xA4000〜0x10FFFF の表引き、16MB 未満の近道より上、拡張メモリより上の、もともと遅いところでだけ見て、
 * オンなら memp_read8_wab などを呼ぶ (オフのときに速い経路が重くならないようにするため。
 * NP21/W のように関数の始めに書くと、メモリを読み書きするたびに判定を通り、W2K の起動が 4% ほど遅くなった)。
 * memp_read8 などは、memp_read32 などに取り込まれるとそちらの速い経路にスタック フレームができるので、取り込ませない (NOINLINE) */
#if defined(__GNUC__)
#define WAB_UNLIKELY(x)	__builtin_expect(!!(x), 0)
#define NOINLINE		__attribute__((noinline))
#else
#define WAB_UNLIKELY(x)	(x)
#define NOINLINE
#endif

static SINT32 memp_wab_read8(UINT32 address) {
	if(np2clvga.enabled && cirrusvga_opaque && (cirrusvga_wab_46e8 & 0x08)){
		UINT32 vramWndAddr = np2clvga.VRAMWindowAddr;
		UINT32 vramWndAddr2 = np2clvga.VRAMWindowAddr2;
		UINT32 vramWndAddr3 = np2clvga.VRAMWindowAddr3;
		if(np2clvga.pciLFB_Addr && (address & np2clvga.pciLFB_Mask) == np2clvga.pciLFB_Addr){
			UINT32 addrofs = address - np2clvga.pciLFB_Addr;
			if(addrofs < 0x1000000){
				return((SINT32)((cirrus_linear_readb(cirrusvga_opaque, address)) & 0xff));
			}else if( addrofs < 0x1000000 + 0x400000){
				return((SINT32)((cirrus_linear_bitblt_readb(cirrusvga_opaque, address)) & 0xff));
			}else{
				return(0xff);
			}
		}else if(np2clvga.pciMMIO_Addr && (address & np2clvga.pciMMIO_Mask) == np2clvga.pciMMIO_Addr){
			if(np2clvga.gd54xxtype==CIRRUS_98ID_PCI || ((np2clvga.pciMMIO_Addr & 0xfff00000) != 0xf00000 || !(gdc.analog & ((1 << GDCANALOG_256) | (1 << GDCANALOG_256E)))))
				return((SINT32)((cirrus_mmio_read[0](cirrusvga_opaque, address)) & 0xff));
		}
		if(np2clvga.gd54xxtype!=CIRRUS_98ID_PCI){
			if(vramWndAddr){
				if(vramWndAddr <= address){
					if(address < vramWndAddr + VRAMWINDOW_SIZE){
						return((SINT32)((cirrus_linear_readb(cirrusvga_opaque, address)) & 0xff));
					}else if(address < vramWndAddr + VRAMWINDOW_SIZE + EXT_WINDOW_SIZE){
						if(address >= vramWndAddr + VRAMWINDOW_SIZE + EXT_WINDOW_SHFT)
							return((SINT32)((cirrus_linear_readb(cirrusvga_opaque, address)) & 0xff));
					}
				}
			}
			if(vramWndAddr3){
				UINT32 addr3 = address;
				if(vramWndAddr3 <= addr3 && addr3 < vramWndAddr3 + VRA3WINDOW_SIZEX && !(gdc.analog & ((1 << GDCANALOG_256) | (1 << GDCANALOG_256E)))){
					return((SINT32)((CIRRUS_VRAMWND3_FUNC_rb(cirrusvga_opaque, addr3)) & 0xff));
				}
			}
			if(vramWndAddr2 && (vramWndAddr2 != 0xE0000 || !(gdc.analog & ((1 << GDCANALOG_16) | (1 << GDCANALOG_256) | (1 << GDCANALOG_256E))))){
				UINT32 addr2 = address;
				if((vramWndAddr2 & 0xfff00000UL) == 0){
					UINT32 addrtmp = addr2 & 0xfff80000UL;
					if(addrtmp == 0xfff80000UL || addrtmp == 0x00f80000UL){
						// XXX: 0xFFFA0000 - 0xFFFFFFFF or 0xFA0000 - 0xFFFFFF
						addr2 = addr2 & 0xfffff;
					}
				}
				if((addr2 & CIRRUS_VRAMWINDOW2MASK) == vramWndAddr2){
					return((SINT32)((CIRRUS_VRAMWND2_FUNC_rb(cirrusvga_opaque, addr2)) & 0xff));
				}
			}
		}
	}
	return(-1);
}

static SINT32 memp_wab_read16(UINT32 address) {
	if(np2clvga.enabled && cirrusvga_opaque && (cirrusvga_wab_46e8 & 0x08)){
		UINT32 vramWndAddr = np2clvga.VRAMWindowAddr;
		UINT32 vramWndAddr2 = np2clvga.VRAMWindowAddr2;
		UINT32 vramWndAddr3 = np2clvga.VRAMWindowAddr3;
		if(np2clvga.pciLFB_Addr && (address & np2clvga.pciLFB_Mask) == np2clvga.pciLFB_Addr){
			UINT32 addrofs = address - np2clvga.pciLFB_Addr;
			if(addrofs < 0x1000000){
				return((SINT32)((cirrus_linear_readw(cirrusvga_opaque, address)) & 0xffff));
			}else if( addrofs < 0x1000000 + 0x400000){
				return((SINT32)((cirrus_linear_bitblt_readw(cirrusvga_opaque, address)) & 0xffff));
			}else{
				return(0xffff);
			}
		}else if(np2clvga.pciMMIO_Addr && (address & np2clvga.pciMMIO_Mask) == np2clvga.pciMMIO_Addr){
			if(np2clvga.gd54xxtype==CIRRUS_98ID_PCI || ((np2clvga.pciMMIO_Addr & 0xfff00000) != 0xf00000 || !(gdc.analog & ((1 << GDCANALOG_256) | (1 << GDCANALOG_256E)))))
				return((SINT32)((cirrus_mmio_read[1](cirrusvga_opaque, address)) & 0xffff));
		}
		if(np2clvga.gd54xxtype!=CIRRUS_98ID_PCI){
			if(vramWndAddr){
				if(vramWndAddr <= address){
					if(address < vramWndAddr + VRAMWINDOW_SIZE){
						return((SINT32)((cirrus_linear_readw(cirrusvga_opaque, address)) & 0xffff));
					}else if(address < vramWndAddr + VRAMWINDOW_SIZE + EXT_WINDOW_SIZE){
						if(address >= vramWndAddr + VRAMWINDOW_SIZE + EXT_WINDOW_SHFT)
							return((SINT32)((cirrus_linear_readw(cirrusvga_opaque, address)) & 0xffff));
					}
				}
			}
			if(vramWndAddr3){
				UINT32 addr3 = address;
				if(vramWndAddr3 <= addr3 && addr3 < vramWndAddr3 + VRA3WINDOW_SIZEX && !(gdc.analog & ((1 << GDCANALOG_256) | (1 << GDCANALOG_256E)))){
					return((SINT32)((CIRRUS_VRAMWND3_FUNC_rw(cirrusvga_opaque, addr3)) & 0xffff));
				}
			}
			if(vramWndAddr2 && (vramWndAddr2 != 0xE0000 || !(gdc.analog & ((1 << GDCANALOG_16) | (1 << GDCANALOG_256) | (1 << GDCANALOG_256E))))){
				UINT32 addr2 = address;
				if((vramWndAddr2 & 0xfff00000UL) == 0){
					UINT32 addrtmp = addr2 & 0xfff80000UL;
					if(addrtmp == 0xfff80000UL || addrtmp == 0x00f80000UL){
						// XXX: 0xFFFA0000 - 0xFFFFFFFF or 0xFA0000 - 0xFFFFFF
						addr2 = addr2 & 0xfffff;
					}
				}
				if((addr2 & CIRRUS_VRAMWINDOW2MASK) == vramWndAddr2){
					return((SINT32)((CIRRUS_VRAMWND2_FUNC_rw(cirrusvga_opaque, addr2)) & 0xffff));
				}
			}
		}
	}
	return(-1);
}

static int memp_wab_write8(UINT32 address, REG8 value) {
	if(np2clvga.enabled && cirrusvga_opaque && (cirrusvga_wab_46e8 & 0x08)){
		UINT32 vramWndAddr = np2clvga.VRAMWindowAddr;
		UINT32 vramWndAddr2 = np2clvga.VRAMWindowAddr2;
		UINT32 vramWndAddr3 = np2clvga.VRAMWindowAddr3;
		if(np2clvga.pciLFB_Addr && (address & np2clvga.pciLFB_Mask) == np2clvga.pciLFB_Addr){
			UINT32 addrofs = address - np2clvga.pciLFB_Addr;
			if(addrofs < 0x1000000){
				cirrus_linear_writeb(cirrusvga_opaque, address, value);
			}else if( addrofs < 0x1000000 + 0x400000){
				cirrus_linear_bitblt_writeb(cirrusvga_opaque, address, value);
			}
			return(1);
		}else if(np2clvga.pciMMIO_Addr && (address & np2clvga.pciMMIO_Mask) == np2clvga.pciMMIO_Addr){
			cirrus_mmio_write[0](cirrusvga_opaque, address, value);
			if(np2clvga.gd54xxtype==CIRRUS_98ID_PCI)
				return(1);
		}
		//if(TEST_START_ADDR < address && address <= TEST_END_ADDR){
		//	printf("%d: %d\n", address, value);
		//}
#if defined(SUPPORT_VGA_MODEX)
		// PC/AT互換機 標準VGA相当 書き込み限定で許可
		if(np2clvga.modex && vramWndAddr3==0xa0000){
			UINT32 addr3 = address;
			if(vramWndAddr3 <= addr3 && addr3 < vramWndAddr3 + VRA3WINDOW_SIZEX){
				cirrus_vga_mem_writeb(cirrusvga_opaque, addr3, value);
				vramWndAddr3 = 0;
			}
		}
#endif
		if(np2clvga.gd54xxtype!=CIRRUS_98ID_PCI){
			if(vramWndAddr){
				if(vramWndAddr <= address){
					if(address < vramWndAddr + VRAMWINDOW_SIZE){
						g_cirrus_linear_write[0](cirrusvga_opaque, address, value);
						return(1);
					}else if(address < vramWndAddr + VRAMWINDOW_SIZE + EXT_WINDOW_SIZE){
						if(address >= vramWndAddr + VRAMWINDOW_SIZE + EXT_WINDOW_SHFT){
							g_cirrus_linear_write[0](cirrusvga_opaque, address, value);
							return(1);
						}
					}
				}
			}
			if(vramWndAddr3){
				UINT32 addr3 = address;
				if(vramWndAddr3 <= addr3 && addr3 < vramWndAddr3 + VRA3WINDOW_SIZEX){
					CIRRUS_VRAMWND3_FUNC_wb(cirrusvga_opaque, addr3, value);
					//TRACEOUT(("mem (write8): %x", address));
					//if(!(gdc.analog & ((1 << GDCANALOG_256) | (1 << GDCANALOG_256E))))
					//	return(1);
				}
			}
			if(vramWndAddr2 && (vramWndAddr2 != 0xE0000 || !(gdc.analog & ((1 << GDCANALOG_16) | (1 << GDCANALOG_256) | (1 << GDCANALOG_256E))))){
				UINT32 addr2 = address;
				if((vramWndAddr2 & 0xfff00000UL) == 0){
					UINT32 addrtmp = addr2 & 0xfff80000UL;
					if(addrtmp == 0xfff80000UL || addrtmp == 0x00f80000UL){
						// XXX: 0xFFFA0000 - 0xFFFFFFFF or 0xFA0000 - 0xFFFFFF
						addr2 = addr2 & 0xfffff;
					}
				}
				if((addr2 & CIRRUS_VRAMWINDOW2MASK) == vramWndAddr2){
					CIRRUS_VRAMWND2_FUNC_wb(cirrusvga_opaque, addr2, value);
					//if((vramWndAddr2 != 0xE0000 || !(gdc.analog & ((1 << GDCANALOG_16) | (1 << GDCANALOG_256) | (1 << GDCANALOG_256E)))) && !(gdc.display & (1 << GDCDISP_31))) 
					//	return(1);
				}
			}
		}
	}
	return(0);
}

static int memp_wab_write16(UINT32 address, REG16 value) {
	if(np2clvga.enabled && cirrusvga_opaque && (cirrusvga_wab_46e8 & 0x08)){
		UINT32 vramWndAddr = np2clvga.VRAMWindowAddr;
		UINT32 vramWndAddr2 = np2clvga.VRAMWindowAddr2;
		UINT32 vramWndAddr3 = np2clvga.VRAMWindowAddr3;
		if(np2clvga.pciLFB_Addr && (address & np2clvga.pciLFB_Mask) == np2clvga.pciLFB_Addr){
			UINT32 addrofs = address - np2clvga.pciLFB_Addr;
			if(addrofs < 0x1000000){
				cirrus_linear_writew(cirrusvga_opaque, address, value);
			}else if( addrofs < 0x1000000 + 0x400000){
				cirrus_linear_bitblt_writew(cirrusvga_opaque, address, value);
			}
			return(1);
		}else if(np2clvga.pciMMIO_Addr && (address & np2clvga.pciMMIO_Mask) == np2clvga.pciMMIO_Addr){
			cirrus_mmio_write[1](cirrusvga_opaque, address, value);
			if(np2clvga.gd54xxtype==CIRRUS_98ID_PCI)
				return(1);
		}
		//if(TEST_START_ADDR < address && address <= TEST_END_ADDR){
		//	printf("%d: %d\n", address, value);
		//}
#if defined(SUPPORT_VGA_MODEX)
		// PC/AT互換機 標準VGA相当 書き込み限定で許可
		if(np2clvga.modex && vramWndAddr3==0xa0000){
			UINT32 addr3 = address;
			if(vramWndAddr3 <= addr3 && addr3 < vramWndAddr3 + VRA3WINDOW_SIZEX){
				cirrus_vga_mem_writew(cirrusvga_opaque, addr3, value);
				vramWndAddr3 = 0;
			}
		}
#endif
		if(np2clvga.gd54xxtype!=CIRRUS_98ID_PCI){
			if(vramWndAddr){
				if(vramWndAddr <= address){
					if(address < vramWndAddr + VRAMWINDOW_SIZE){
						g_cirrus_linear_write[1](cirrusvga_opaque, address, value);
						return(1);
					}else if(address < vramWndAddr + VRAMWINDOW_SIZE + EXT_WINDOW_SIZE){
						if(address >= vramWndAddr + VRAMWINDOW_SIZE + EXT_WINDOW_SHFT){
							g_cirrus_linear_write[1](cirrusvga_opaque, address, value);
							return(1);
						}
					}
				}
			}
			if(vramWndAddr3){
				UINT32 addr3 = address;
				if(vramWndAddr3 <= addr3 && addr3 < vramWndAddr3 + VRA3WINDOW_SIZEX){
					CIRRUS_VRAMWND3_FUNC_ww(cirrusvga_opaque, addr3, value);
					//TRACEOUT(("mem (write16): %x", address));
					//if(!(gdc.analog & ((1 << GDCANALOG_256) | (1 << GDCANALOG_256E))))
					//	return(1);
				}
			}
			if(vramWndAddr2 && (vramWndAddr2 != 0xE0000 || !(gdc.analog & ((1 << GDCANALOG_16) | (1 << GDCANALOG_256) | (1 << GDCANALOG_256E))))){
				UINT32 addr2 = address;
				if((vramWndAddr2 & 0xfff00000UL) == 0){
					UINT32 addrtmp = addr2 & 0xfff80000UL;
					if(addrtmp == 0xfff80000UL || addrtmp == 0x00f80000UL){
						// XXX: 0xFFFA0000 - 0xFFFFFFFF or 0xFA0000 - 0xFFFFFF
						addr2 = addr2 & 0xfffff;
					}
				}
				if((addr2 & CIRRUS_VRAMWINDOW2MASK) == vramWndAddr2){
					CIRRUS_VRAMWND2_FUNC_ww(cirrusvga_opaque, addr2, value);
					//if((vramWndAddr2 != 0xE0000 || !(gdc.analog & ((1 << GDCANALOG_16) | (1 << GDCANALOG_256) | (1 << GDCANALOG_256E)))) && !(gdc.display & (1 << GDCDISP_31))) 
					//	return(1);
				}
			}
		}
	}
	return(0);
}

#endif

// ----

#if defined(SUPPORT_CL_GD5430)
static REG8 NOINLINE MEMCALL memp_read8_main(UINT32 address) {	/* ANDROID-WAB: 元の memp_read8 */
#else
REG8 MEMCALL memp_read8(UINT32 address) {
#endif

	if (address < I286_MEMREADMAX) {
		return(mem[address]);
	}
	else {
		address = address & CPU_ADRSMASK;
		if (address < USE_HIMEM) {
			return(memfn0.rd8[address >> 15](address));
		}
		else if (address < CPU_EXTLIMIT16) {
			return(CPU_EXTMEMBASE[address]);
		}
		else if (address < 0x00f00000) {
			return(0xff);
		}
		else if (address < 0x01000000) {
			return(memfnf.rd8[(address >> 17) & 7](address));
		}
#if defined(CPU_EXTLIMIT)
		else if (address < CPU_EXTLIMIT) {
			return(CPU_EXTMEMBASE[address]);
		}
#endif	// defined(CPU_EXTLIMIT)
#if defined(SUPPORT_PC9821)
		else if ((address >= 0xfff00000) && (address < 0xfff80000)) {
			return(memvgaf_rd8(address));
		}
#endif	// defined(SUPPORT_PC9821)
		else {
//			TRACEOUT(("out of mem (read8): %x", address));
			return(0xff);
		}
	}
}

#if defined(SUPPORT_CL_GD5430)
/* ANDROID-WAB: ウィンドウアクセラレータがオンのとき、NP21/W と同じに窓を調べてから元の読み書きをする */
static REG8 NOINLINE MEMCALL memp_read8_wab(UINT32 address) {

	SINT32	val;

	val = memp_wab_read8(address);
	if (val >= 0) {
		return((REG8)val);
	}
	return(memp_read8_main(address));
}

/* ANDROID-WAB: メイン メモリと拡張メモリは元の memp_read8 と同じ命令。それ以外は、オンなら memp_read8_wab、オフなら元の memp_read8 */
REG8 NOINLINE MEMCALL memp_read8(UINT32 address) {

	UINT32	pos;

	if (address < I286_MEMREADMAX) {
		return(mem[address]);
	}
	pos = address & CPU_ADRSMASK;
	if (pos < USE_HIMEM) {
		if (WAB_UNLIKELY(np2clvga.enabled)) {
			return(memp_read8_wab(address));
		}
		return(memfn0.rd8[pos >> 15](pos));
	}
	else if (pos < CPU_EXTFASTLIMIT16) {
		return(CPU_EXTMEMBASE[pos]);
	}
	else if (pos < 0x01000000) {
	}
	else if (pos < CPU_EXTFASTLIMIT) {
		return(CPU_EXTMEMBASE[pos]);
	}
	if (WAB_UNLIKELY(np2clvga.enabled)) {
		return(memp_read8_wab(address));
	}
	return(memp_read8_main(address));
}
#endif

#if defined(SUPPORT_CL_GD5430)
static REG16 NOINLINE MEMCALL memp_read16_main(UINT32 address) {	/* ANDROID-WAB: 元の memp_read16 */
#else
REG16 MEMCALL memp_read16(UINT32 address) {
#endif

	REG16	ret;

	if (address < (I286_MEMREADMAX - 1)) {
		return(LOADINTELWORD(mem + address));
	}
	else if ((address + 1) & 0x7fff) {			// non 32kb boundary
		address = address & CPU_ADRSMASK;
		if (address < USE_HIMEM) {
			return(memfn0.rd16[address >> 15](address));
		}
		else if (address < CPU_EXTLIMIT16) {
			return(LOADINTELWORD(CPU_EXTMEMBASE + address));
		}
		else if (address < 0x00f00000) {
			return(0xffff);
		}
		else if (address < 0x01000000) {
			return(memfnf.rd16[(address >> 17) & 7](address));
		}
#if defined(CPU_EXTLIMIT)
		else if (address < CPU_EXTLIMIT) {
			return(LOADINTELWORD(CPU_EXTMEMBASE + address));
		}
#endif	// defined(CPU_EXTLIMIT)
#if defined(SUPPORT_PC9821)
		else if ((address >= 0xfff00000) && (address < 0xfff80000)) {
			return(memvgaf_rd16(address));
		}
#endif	// defined(SUPPORT_PC9821)
		else {
//			TRACEOUT(("out of mem (read16): %x", address));
			return(0xffff);
		}
	}
	else {
		ret = memp_read8(address + 0);
		ret += (REG16)(memp_read8(address + 1) << 8);
		return(ret);
	}
}

#if defined(SUPPORT_CL_GD5430)
/* ANDROID-WAB: ウィンドウアクセラレータがオンのとき、NP21/W と同じに窓を調べてから元の読み書きをする */
static REG16 NOINLINE MEMCALL memp_read16_wab(UINT32 address) {

	SINT32	val;

	val = memp_wab_read16(address);
	if (val >= 0) {
		return((REG16)val);
	}
	return(memp_read16_main(address));
}

/* ANDROID-WAB: メイン メモリと拡張メモリは元の memp_read16 と同じ命令。32KB の境目は元の memp_read16 (memp_read8 を 2 回) */
REG16 NOINLINE MEMCALL memp_read16(UINT32 address) {

	UINT32	pos;

	if (address < (I286_MEMREADMAX - 1)) {
		return(LOADINTELWORD(mem + address));
	}
	else if ((address + 1) & 0x7fff) {			// non 32kb boundary
		pos = address & CPU_ADRSMASK;
		if (pos < USE_HIMEM) {
			if (WAB_UNLIKELY(np2clvga.enabled)) {
				return(memp_read16_wab(address));
			}
			return(memfn0.rd16[pos >> 15](pos));
		}
		else if (pos < CPU_EXTFASTLIMIT16) {
			return(LOADINTELWORD(CPU_EXTMEMBASE + pos));
		}
		else if (pos < 0x01000000) {
		}
		else if (pos < CPU_EXTFASTLIMIT) {
			return(LOADINTELWORD(CPU_EXTMEMBASE + pos));
		}
		if (WAB_UNLIKELY(np2clvga.enabled)) {
			return(memp_read16_wab(address));
		}
	}
	return(memp_read16_main(address));
}
#endif

#if defined(IA32_TLB_HOSTPTR)
/* ANDROID-FAST: ROM (E8000〜FFFFF) の中の命令を直接読むための場所。普通に読むと別のところへ進むときは NULL。
 * バンクは I/O で切り替わるので、呼んだ側は I/O のあとまで覚えておかない (fastloop.mcr) */
const UINT8 * MEMCALL memp_rom_hostptr(UINT32 address) {

	MEM8READ	fn;

	address &= CPU_ADRSMASK;
	if ((address < 0xe8000) || (address >= 0x100000)) {
		return(NULL);
	}
#if defined(SUPPORT_CL_GD5430)
	/* memp_wab_read8 が受け持つ窓なら NULL (窓は 32KB 以上の区切りなので、ページの中では同じ) */
	if (np2clvga.enabled && (cirrusvga_wab_46e8 & 0x08)) {
		if ((np2clvga.pciLFB_Addr && ((address & np2clvga.pciLFB_Mask) == np2clvga.pciLFB_Addr)) ||
			(np2clvga.pciMMIO_Addr && ((address & np2clvga.pciMMIO_Mask) == np2clvga.pciMMIO_Addr)) ||
			(np2clvga.VRAMWindowAddr && (np2clvga.VRAMWindowAddr <= address)) ||
			(np2clvga.VRAMWindowAddr2 && ((address & CIRRUS_VRAMWINDOW2MASK) == np2clvga.VRAMWindowAddr2)) ||
			(np2clvga.VRAMWindowAddr3 && ((address - np2clvga.VRAMWindowAddr3) < VRA3WINDOW_SIZEX))) {
			return(NULL);
		}
	}
#endif
	fn = memfn0.rd8[address >> 15];
	if (fn == memmain_rd8) {
		return(mem + address);
	}
	if (fn == memf800_rd8) {
		return(mem + address + ((CPU_ITFBANK) ? VRAM_STEP : 0));
	}
	return(NULL);
}
#endif

UINT32 MEMCALL memp_read32(UINT32 address) {

	UINT32	pos;
	UINT32	ret;

	if (address < (I286_MEMREADMAX - 3)) {
		return(LOADINTELDWORD(mem + address));
	}
	else if (address >= USE_HIMEM) {
		pos = address & CPU_ADRSMASK;
		/* ANDROID-WAB: 窓にかかるところは近道の上限より上になり、memp_read16・memp_write16 を通る */
		if (((pos + 3) >= (USE_HIMEM + 3)) && ((pos + 3) < MEMP_EXTFASTLIMIT16)) {	/* ANDROID-FAST: 4GB の終わりで pos + 3 が 0 に戻るときは入れない */
			return(LOADINTELDWORD(CPU_EXTMEMBASE + pos));
		}
	}
	if (!(address & 1)) {
		ret = memp_read16(address + 0);
		ret += (UINT32)memp_read16(address + 2) << 16;
	}
	else {
		ret = memp_read8(address + 0);
		ret += (UINT32)memp_read16(address + 1) << 8;
		ret += (UINT32)memp_read8(address + 3) << 24;
	}
	return(ret);
}

#if defined(SUPPORT_CL_GD5430)
static void NOINLINE MEMCALL memp_write8_main(UINT32 address, REG8 value) {	/* ANDROID-WAB: 元の memp_write8 */
#else
void MEMCALL memp_write8(UINT32 address, REG8 value) {
#endif

	if (address < I286_MEMWRITEMAX) {
		mem[address] = (UINT8)value;
	}
	else {
		address = address & CPU_ADRSMASK;
		if (address < USE_HIMEM) {
			memfn0.wr8[address >> 15](address, value);
		}
		else if (address < CPU_EXTLIMIT16) {
			CPU_EXTMEMBASE[address] = (UINT8)value;
		}
		else if (address < 0x00f00000) {
		}
		else if (address < 0x01000000) {
			memfnf.wr8[(address >> 17) & 7](address, value);
		}
#if defined(CPU_EXTLIMIT)
		else if (address < CPU_EXTLIMIT) {
			CPU_EXTMEMBASE[address] = (UINT8)value;
		}
#endif	// defined(CPU_EXTLIMIT)
#if defined(SUPPORT_PC9821)
		else if ((address >= 0xfff00000) && (address < 0xfff80000)) {
			memvgaf_wr8(address, value);
		}
#endif	// defined(SUPPORT_PC9821)
		else {
//			TRACEOUT(("out of mem (write8): %x", address));
		}
	}
}

#if defined(SUPPORT_CL_GD5430)
/* ANDROID-WAB: ウィンドウアクセラレータがオンのとき、NP21/W と同じに窓を調べてから元の読み書きをする */
static void NOINLINE MEMCALL memp_write8_wab(UINT32 address, REG8 value) {

	if (!memp_wab_write8(address, value)) {
		memp_write8_main(address, value);
	}
}

/* ANDROID-WAB: メイン メモリと拡張メモリは元の memp_write8 と同じ命令。それ以外は、オンなら memp_write8_wab、オフなら元の memp_write8 */
void NOINLINE MEMCALL memp_write8(UINT32 address, REG8 value) {

	UINT32	pos;

	if (address < I286_MEMWRITEMAX) {
		mem[address] = (UINT8)value;
		return;
	}
	pos = address & CPU_ADRSMASK;
	if (pos < USE_HIMEM) {
		if (WAB_UNLIKELY(np2clvga.enabled)) {
			memp_write8_wab(address, value);
			return;
		}
		memfn0.wr8[pos >> 15](pos, value);
		return;
	}
	else if (pos < CPU_EXTFASTLIMIT16) {
		CPU_EXTMEMBASE[pos] = (UINT8)value;
		return;
	}
	else if (pos < 0x01000000) {
	}
	else if (pos < CPU_EXTFASTLIMIT) {
		CPU_EXTMEMBASE[pos] = (UINT8)value;
		return;
	}
	if (WAB_UNLIKELY(np2clvga.enabled)) {
		memp_write8_wab(address, value);
		return;
	}
	memp_write8_main(address, value);
}
#endif

#if defined(SUPPORT_CL_GD5430)
static void NOINLINE MEMCALL memp_write16_main(UINT32 address, REG16 value) {	/* ANDROID-WAB: 元の memp_write16 */
#else
void MEMCALL memp_write16(UINT32 address, REG16 value) {
#endif

	if (address < (I286_MEMWRITEMAX - 1)) {
		STOREINTELWORD(mem + address, value);
	}
	else if ((address + 1) & 0x7fff) {			// non 32kb boundary
		address = address & CPU_ADRSMASK;
		if (address < USE_HIMEM) {
			memfn0.wr16[address >> 15](address, value);
		}
		else if (address < CPU_EXTLIMIT16) {
			STOREINTELWORD(CPU_EXTMEMBASE + address, value);
		}
		else if (address < 0x00f00000) {
		}
		else if (address < 0x01000000) {
			memfnf.wr16[(address >> 17) & 7](address, value);
		}
#if defined(CPU_EXTLIMIT)
		else if (address < CPU_EXTLIMIT) {
			STOREINTELWORD(CPU_EXTMEMBASE + address, value);
		}
#endif	// defined(CPU_EXTLIMIT)
#if defined(SUPPORT_PC9821)
		else if ((address >= 0xfff00000) && (address < 0xfff80000)) {
			memvgaf_wr16(address, value);
		}
#endif	// defined(SUPPORT_PC9821)
		else {
//			TRACEOUT(("out of mem (write16): %x", address));
		}
	}
	else {
		memp_write8(address + 0, (UINT8)value);
		memp_write8(address + 1, (UINT8)(value >> 8));
	}
}

#if defined(SUPPORT_CL_GD5430)
/* ANDROID-WAB: ウィンドウアクセラレータがオンのとき、NP21/W と同じに窓を調べてから元の読み書きをする */
static void NOINLINE MEMCALL memp_write16_wab(UINT32 address, REG16 value) {

	if (!memp_wab_write16(address, value)) {
		memp_write16_main(address, value);
	}
}

/* ANDROID-WAB: メイン メモリと拡張メモリは元の memp_write16 と同じ命令。32KB の境目は元の memp_write16 (memp_write8 を 2 回) */
void NOINLINE MEMCALL memp_write16(UINT32 address, REG16 value) {

	UINT32	pos;

	if (address < (I286_MEMWRITEMAX - 1)) {
		STOREINTELWORD(mem + address, value);
		return;
	}
	else if ((address + 1) & 0x7fff) {			// non 32kb boundary
		pos = address & CPU_ADRSMASK;
		if (pos < USE_HIMEM) {
			if (WAB_UNLIKELY(np2clvga.enabled)) {
				memp_write16_wab(address, value);
				return;
			}
			memfn0.wr16[pos >> 15](pos, value);
			return;
		}
		else if (pos < CPU_EXTFASTLIMIT16) {
			STOREINTELWORD(CPU_EXTMEMBASE + pos, value);
			return;
		}
		else if (pos < 0x01000000) {
		}
		else if (pos < CPU_EXTFASTLIMIT) {
			STOREINTELWORD(CPU_EXTMEMBASE + pos, value);
			return;
		}
		if (WAB_UNLIKELY(np2clvga.enabled)) {
			memp_write16_wab(address, value);
			return;
		}
	}
	memp_write16_main(address, value);
}
#endif

void MEMCALL memp_write32(UINT32 address, UINT32 value) {

	UINT32	pos;

	if (address < (I286_MEMWRITEMAX - 3)) {
		STOREINTELDWORD(mem + address, value);
		return;
	}
	else if (address >= USE_HIMEM) {
		pos = address & CPU_ADRSMASK;
		/* ANDROID-WAB: 窓にかかるところは近道の上限より上になり、memp_read16・memp_write16 を通る */
		if (((pos + 3) >= (USE_HIMEM + 3)) && ((pos + 3) < MEMP_EXTFASTLIMIT16)) {	/* ANDROID-FAST: 4GB の終わりで pos + 3 が 0 に戻るときは入れない */
			STOREINTELDWORD(CPU_EXTMEMBASE + pos, value);
			return;
		}
	}
	if (!(address & 1)) {
		memp_write16(address + 0, (UINT16)value);
		memp_write16(address + 2, (UINT16)(value >> 16));
	}
	else {
		memp_write8(address + 0, (UINT8)value);
		memp_write16(address + 1, (UINT16)(value >> 8));
		memp_write8(address + 3, (UINT8)(value >> 24));
	}
}


void MEMCALL memp_reads(UINT32 address, void *dat, UINT leng) {

	UINT8 *out = (UINT8 *)dat;
	UINT diff;

	/* fast memory access */
	if ((address + leng) < I286_MEMREADMAX) {
		CopyMemory(dat, mem + address, leng);
		return;
	}
	address = address & CPU_ADRSMASK;
	/* ANDROID-WAB: 窓にかかるところは近道の上限より上になり、memp_read8・memp_write8 を通る */
	if ((address >= USE_HIMEM) && (address < MEMP_EXTFASTLIMIT16)) {
		diff = MEMP_EXTFASTLIMIT16 - address;
		if (diff >= leng) {
			CopyMemory(dat, CPU_EXTMEMBASE + address, leng);
			return;
		}
		CopyMemory(dat, CPU_EXTMEMBASE + address, diff);
		out += diff;
		leng -= diff;
		address += diff;
	}

	/* slow memory access */
	while (leng-- > 0) {
		*out++ = memp_read8(address++);
	}
}

void MEMCALL memp_writes(UINT32 address, const void *dat, UINT leng) {

	const UINT8 *out = (UINT8 *)dat;
	UINT diff;

	/* fast memory access */
	if ((address + leng) < I286_MEMREADMAX) {
		CopyMemory(mem + address, dat, leng);
		return;
	}
	address = address & CPU_ADRSMASK;
	/* ANDROID-WAB: 窓にかかるところは近道の上限より上になり、memp_read8・memp_write8 を通る */
	if ((address >= USE_HIMEM) && (address < MEMP_EXTFASTLIMIT16)) {
		diff = MEMP_EXTFASTLIMIT16 - address;
		if (diff >= leng) {
			CopyMemory(CPU_EXTMEMBASE + address, dat, leng);
			return;
		}
		CopyMemory(CPU_EXTMEMBASE + address, dat, diff);
		out += diff;
		leng -= diff;
		address += diff;
	}

	/* slow memory access */
	while (leng-- > 0) {
		memp_write8(address++, *out++);
	}
}


// ---- Logical Space (BIOS)

static UINT32 MEMCALL physicaladdr(UINT32 addr, BOOL wr) {

	UINT32	a;
	UINT32	pde;
	UINT32	pte;

	a = CPU_STAT_PDE_BASE + ((addr >> 20) & 0xffc);
	pde = memp_read32(a);
	if (!(pde & CPU_PDE_PRESENT)) {
		goto retdummy;
	}
	if (!(pde & CPU_PDE_ACCESS)) {
		memp_write8(a, (UINT8)(pde | CPU_PDE_ACCESS));
	}
	a = (pde & CPU_PDE_BASEADDR_MASK) + ((addr >> 10) & 0xffc);
	pte = cpu_memoryread_d(a);
	if (!(pte & CPU_PTE_PRESENT)) {
		goto retdummy;
	}
	if (!(pte & CPU_PTE_ACCESS)) {
		memp_write8(a, (UINT8)(pte | CPU_PTE_ACCESS));
	}
	if ((wr) && (!(pte & CPU_PTE_DIRTY))) {
		memp_write8(a, (UINT8)(pte | CPU_PTE_DIRTY));
	}
	addr = (pte & CPU_PTE_BASEADDR_MASK) + (addr & 0x00000fff);
	return(addr);

 retdummy:
	return(0x01000000);	/* XXX */
}


void MEMCALL meml_reads(UINT32 address, void *dat, UINT leng) {

	UINT	size;

	if (!CPU_STAT_PAGING) {
		memp_reads(address, dat, leng);
	}
	else {
		while(leng) {
			size = 0x1000 - (address & 0xfff);
			size = min(size, leng);
			memp_reads(physicaladdr(address, FALSE), dat, size);
			address += size;
			dat = ((UINT8 *)dat) + size;
			leng -= size;
		}
	}
}

void MEMCALL meml_writes(UINT32 address, const void *dat, UINT leng) {

	UINT	size;

	if (!CPU_STAT_PAGING) {
		memp_writes(address, dat, leng);
	}
	else {
		while(leng) {
			size = 0x1000 - (address & 0xfff);
			size = min(size, leng);
			memp_writes(physicaladdr(address, TRUE), dat, size);
			address += size;
			dat = ((UINT8 *)dat) + size;
			leng -= size;
		}
	}
}


REG8 MEMCALL memr_read8(UINT seg, UINT off) {

	UINT32	addr;

	addr = (seg << 4) + LOW16(off);
	if (CPU_STAT_PAGING) {
		addr = physicaladdr(addr, FALSE);
	}
	return(memp_read8(addr));
}

REG16 MEMCALL memr_read16(UINT seg, UINT off) {

	UINT32	addr;

	addr = (seg << 4) + LOW16(off);
	if (!CPU_STAT_PAGING) {
		return(memp_read16(addr));
	}
	else if ((addr + 1) & 0xfff) {
		return(memp_read16(physicaladdr(addr, FALSE)));
	}
	return(memr_read8(seg, off) + (memr_read8(seg, off + 1) << 8));
}

void MEMCALL memr_write8(UINT seg, UINT off, REG8 dat) {

	UINT32	addr;

	addr = (seg << 4) + LOW16(off);
	if (CPU_STAT_PAGING) {
		addr = physicaladdr(addr, TRUE);
	}
	memp_write8(addr, dat);
}

void MEMCALL memr_write16(UINT seg, UINT off, REG16 dat) {

	UINT32	addr;

	addr = (seg << 4) + LOW16(off);
	if (!CPU_STAT_PAGING) {
		memp_write16(addr, dat);
	}
	else if ((addr + 1) & 0xfff) {
		memp_write16(physicaladdr(addr, TRUE), dat);
	}
	else {
		memr_write8(seg, off, (REG8)dat);
		memr_write8(seg, off + 1, (REG8)(dat >> 8));
	}
}

void MEMCALL memr_reads(UINT seg, UINT off, void *dat, UINT leng) {

	UINT32	addr;
	UINT	rem;
	UINT	size;

	while(leng) {
		off = LOW16(off);
		addr = (seg << 4) + off;
		rem = 0x10000 - off;
		size = min(leng, rem);
		if (CPU_STAT_PAGING) {
			rem = 0x1000 - (addr & 0xfff);
			size = min(size, rem);
			addr = physicaladdr(addr, FALSE);
		}
		memp_reads(addr, dat, size);
		off += size;
		dat = ((UINT8 *)dat) + size;
		leng -= size;
	}
}

void MEMCALL memr_writes(UINT seg, UINT off, const void *dat, UINT leng) {

	UINT32	addr;
	UINT	rem;
	UINT	size;

	while(leng) {
		off = LOW16(off);
		addr = (seg << 4) + off;
		rem = 0x10000 - off;
		size = min(leng, rem);
		if (CPU_STAT_PAGING) {
			rem = 0x1000 - (addr & 0xfff);
			size = min(size, rem);
			addr = physicaladdr(addr, TRUE);
		}
		memp_writes(addr, dat, size);
		off += size;
		dat = ((UINT8 *)dat) + size;
		leng -= size;
	}
}

#endif
