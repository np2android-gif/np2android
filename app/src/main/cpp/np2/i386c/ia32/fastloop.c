/*
 * ANDROID-FAST: よく使う命令だけを、exec_1step に戻らずに続けて実行するループ (IA32_FASTLOOP)
 *
 * exec_1step は 1 命令ごとに、命令の関数・アドレスの計算・メモリの読み書きの関数を順に呼び、EIP・クロック・フラグを毎回
 * メモリに書く。ここでは命令 1 つを関数 1 つにし、EIP・クロック・フラグを
 * 引数 (レジスタ) に載せたまま、次の命令の関数へ直接進む (musttail)。
 *
 * 決まり:
 *  - 結果 (レジスタ、フラグ、メモリ、クロックの数、割り込みを受ける場所) は exec_1step と同じ。
 *  - 途中でやめることは無い。近道 (paging.h の tlb_hostptr と同じ表) でメモリに届かない、例外になりうる、ここに無い
 *    命令、などのときは、何も変えないうちに命令の先頭に戻り (slow)、その 1 命令を exec_1step に任せる。
 *    例外・I/O・VRAM・TLB の入れ替え・モードの変更は exec_1step の側で起きる (MOV と REP の途中の 1 回だけは、状態を
 *    書き戻してから cpu_vmemory* などを呼ぶので、ここからも起きる)。
 *  - 入るのは、オペランド・アドレス・スタックの大きさがそろった 32 ビットのコード (保護モード) と 16 ビットのコード。
 *
 * フラグの持ち方: fr = 結果 (32 ビットに符号拡張)、fc = 桁上がり (bit31 = 最上位から出た桁、bit30 = その 1 つ下、
 * bit3 = 下位 4 ビットから出た桁)。
 *   ZF = (fr == 0)、SF = fr の bit31、PF = fr の下位 8 ビット、CF = fc の bit31、OF = fc の bit31 ^ bit30、AF = fc の bit3
 */

#include "compiler.h"
#include <stdint.h>
#include "cpu.h"
#include "ia32.mcr"
#include "inst_table.h"
#include "fastloop.h"

#if defined(IA32_FASTLOOP)

#define	LIKELY(c)	__builtin_expect(!!(c), 1)
#define	UNLIKELY(c)	__builtin_expect(!!(c), 0)

/* 測定用のビルドで、命令の数を数えるところ */
#ifndef	FAST_HOOK
#define	FAST_HOOK()
#define	FAST_UNHOOK()
#endif

/* 命令の最も長い長さ。残りがこれより短いページの終わりは exec_1step に任せるので、命令の途中で範囲を出ることは無い */
#define	FAST_MAXINST	16

#define	NEED_R	CPU_DESC_FLAG_READABLE
#define	NEED_W	CPU_DESC_FLAG_WRITABLE

/* フラグの変数から CPU_FLAGL・CPU_OV へ */
#define	FLAGS_EXPORT() \
do { \
	CPU_FLAGL = (UINT8)((szpcflag[(UINT8)fr] & P_FLAG) | ((fr == 0) ? Z_FLAG : 0) \
	    | ((fr >> 24) & S_FLAG) | (fc >> 31) | ((fc & 8) << 1)); \
	CPU_OV = (fc ^ (fc << 1)) & 0x80000000; \
} while (/*CONSTCOND*/ 0)

/* CPU_FLAGL・CPU_OV から変数へ。ZF と SF が両方 1 のように、結果 1 つで表せない組は bad に進む */
#define	FLAGS_IMPORT(bad) \
do { \
	const UINT32 __f = CPU_FLAGL; \
	const UINT32 __c = __f & C_FLAG; \
	if (__f & Z_FLAG) { \
		if ((__f & (S_FLAG | P_FLAG)) != P_FLAG) \
			goto bad; \
		fr = 0; \
	} else { \
		fr = ((__f & S_FLAG) << 24) | 0x100 | ((__f & P_FLAG) ? 0 : 1); \
	} \
	fc = (__c << 31) | ((__c ^ (CPU_OV ? 1 : 0)) << 30) | ((__f & A_FLAG) >> 1); \
} while (/*CONSTCOND*/ 0)

#define	F_CF	(fc >> 31)
#define	F_ZF	(fr == 0)
#define	F_SF	(fr >> 31)
#define	F_OF	((fc ^ (fc << 1)) >> 31)
#define	F_PF	(szpcflag[(UINT8)fr] & P_FLAG)
#define	F_LT	((SINT32)(fr ^ fc ^ (fc << 1)) < 0)	/* SF != OF */

/* 8 ビットのレジスタ (AL CL DL BL AH CH DH BH) */
#define	FR8(n)		(((UINT8 *)&CPU_REGS_DWORD((n) & 3))[((n) >> 2) & 1])

/* セグメントの範囲が 4GB 全部でないとき。いつもの 0 から limit までの形だけを確かめ、ほかは exec_1step に任せる */
STATIC_INLINE BOOL
fast_seg_ok(const descriptor_t *sdp, UINT32 off, UINT len, UINT need)
{

	if (!(sdp->flag & need) || sdp->u.seg.ec)
		return FALSE;
	if (sdp->flag & CPU_DESC_FLAG_WHOLEADR)
		return TRUE;
	return (off <= sdp->u.seg.limit) && ((len - 1) <= sdp->u.seg.limit - off);
}

/*
 * ROM の中の命令を直接読める範囲。バンクは I/O で切り替わるので ia32_codefetch には入れず、ループの中だけで使う
 * (I/O は exec_1step が行い、その後は again から調べ直す)。ページングが有効なときは使わない
 */
static BOOL __attribute__((noinline))
fast_rom_locate(UINT32 eip, UINT32 *start, UINT32 *winlen, const UINT8 **host)
{
	const UINT8 *ptr;
	UINT32 back, rest, len;

	if (CPU_STAT_PAGING || (eip > CPU_CS_DESC.u.seg.limit))
		return FALSE;
	ptr = memp_rom_hostptr(CPU_CS_DESC.u.seg.segbase + eip);
	if (ptr == NULL)
		return FALSE;
	back = (CPU_CS_DESC.u.seg.segbase + eip) & CPU_PAGE_MASK;
	len = CPU_PAGE_SIZE - back;
	if (back > eip)
		back = eip;
	rest = CPU_CS_DESC.u.seg.limit - eip;
	if (rest < len)
		len = rest + 1;
	*start = eip - back;
	*winlen = back + len;
	*host = ptr - back;
	return TRUE;
}

/* リニア アドレスから近道でホスト側の場所へ (paging.h の tlb_hostptr と同じ)。無ければ NULL */
STATIC_INLINE UINT8 *
fast_ptr(const UINT8 *tags, UINT32 laddr, UINT len, int ucrw)
{
	const UINT8 *ep;
	UINT8 *ptr;

	ep = tags + (((laddr >> TLB_ENTRY_SHIFT) & TLB_ENTRY_MASK) * sizeof(struct tlb_fast_entry));
	if (UNLIKELY(*(const UINT32 *)ep != ((laddr + len - 1) & ~(UINT32)CPU_PAGE_MASK)))
		return NULL;
	ptr = ia32_tlb_fast[0][(laddr >> TLB_ENTRY_SHIFT) & TLB_ENTRY_MASK].host + (laddr & CPU_PAGE_MASK);
	if (ptr == NULL)
		__builtin_unreachable();	/* tag が合うなら、場所はある。呼ぶ側の NULL の確認を省かせる */
#if defined(IA32_TLB_HOSTPTR_VERIFY)
	tlb_verify_hostptr(laddr, ucrw | CPU_UCRW_USER, ptr);
#endif
	return ptr;
}

/* REP MOVS・STOS の n 回分 (前から後ろ)。写す先が写す元のすぐ後ろに重なるときは、書いた値をまた読むので 1 回ずつ */
static void
fast_movs(UINT8 *dp, const UINT8 *sp, UINT32 n, UINT32 size)
{
	UINT32 v;

	if (dp <= sp || dp >= sp + n * size) {
		memmove(dp, sp, n * size);
		return;
	}
	switch (size) {
	case 1:
		do {
			*dp++ = *sp++;
		} while (--n);
		break;
	case 2:
		do {
			v = LOADINTELWORD(sp);
			STOREINTELWORD(dp, (UINT16)v);
			sp += 2;
			dp += 2;
		} while (--n);
		break;
	default:
		do {
			v = LOADINTELDWORD(sp);
			STOREINTELDWORD(dp, v);
			sp += 4;
			dp += 4;
		} while (--n);
		break;
	}
}

static void
fast_stos(UINT8 *dp, UINT32 v, UINT32 n, UINT32 size)
{

	switch (size) {
	case 1:
		memset(dp, (UINT8)v, n);
		break;
	case 2:
		do {
			STOREINTELWORD(dp, (UINT16)v);
			dp += 2;
		} while (--n);
		break;
	default:
		do {
			STOREINTELDWORD(dp, v);
			dp += 4;
		} while (--n);
		break;
	}
}

/* REP の途中の 1 回を、元の命令の関数で行う。EIP・フラグ・クロックは呼ぶ前に書き戻しておく */
static void __attribute__((noinline))
fast_rep_one(UINT32 op, BOOL opsize)
{

	CPU_STATSAVE.cpu_inst = CPU_STATSAVE.cpu_inst_default;
	if (opsize)
		CPU_INST_OP32 = !CPU_STATSAVE.cpu_inst_default.op_32;
	CPU_INST_REPUSE = 0xf3;
	(*insttable_1byte[CPU_INST_OP32][op])();
}

/*
 * 命令の関数の引数。どの関数も同じ形なので、レジスタに載ったまま次の命令へ渡る (arm64 では 8 つともレジスタ)。
 * p = 次に読む所、rem = 残りのクロック、fr・fc = フラグ、pend = これ以上なら edge、fl = 下の struct、
 * tagr = 近道の表の tag、op = 今の 1 バイト目 (0F の後なら 2 バイト目)
 */
struct fast_ctx;
#if defined(__aarch64__)
#define	FAST_ARGS	const UINT8 *p, SINT32 rem, UINT32 fr, UINT32 fc, const UINT8 *pend, struct fast_ctx *fl, \
			const UINT8 *tagr, UINT32 op
#define	FAST_PASS	p, rem, fr, fc, pend, fl, tagr, op
#define	FAST_LOCALS
#define	FAST_START	, NULL, 0
#define	TAGR		tagr
#else	/* x86_64 はレジスタで渡せるのが 6 つなので、tagr と op は使うときに読む */
#define	FAST_ARGS	const UINT8 *p, SINT32 rem, UINT32 fr, UINT32 fc, const UINT8 *pend, struct fast_ctx *fl
#define	FAST_PASS	p, rem, fr, fc, pend, fl
#define	FAST_LOCALS	UINT32 op = p[-1]; (void)op;
#define	FAST_START
#define	TAGR		(fl->tagr)
#endif
#define	TAGW		(TAGR + 2 * sizeof(UINT32))	/* tag[2 | user] */
#define	MUSTTAIL	__attribute__((musttail))
typedef void (*FASTOP)(FAST_ARGS);

struct fast_ctx {
	FASTOP optbl[256];
	const UINT8 *tagr;
	const UINT8 *cur;		/* 今の命令の先頭 (前置きも含む) */
	const UINT8 *host;		/* 命令を直接読める範囲の先頭 */
	UINT32 start, winlen;		/* その EIP と長さ */
	UINT32 eipadj;
	UINT32 eip;
	UINT32 ovr;			/* セグメントの前置き */
	UINT32 mreg, msize, ea, seg;	/* memrd・memwr に渡す */
	BOOL real;
	FASTOP optbl_o[256], optbl_s[256];
	FASTOP op2tbl[256], op2tbl_o[256], op2tbl_s[256];
};

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winitializer-overrides"	/* 表は「全部 slow」の上に書き足す */
#endif

#define	FAST_NAME	fast_run32
#define	FAST_AS		32
#include "fastloop.mcr"
#undef	FAST_NAME
#undef	FAST_AS

#define	FAST_NAME	fast_run16
#define	FAST_AS		16
#include "fastloop.mcr"
#undef	FAST_NAME
#undef	FAST_AS

#if defined(__clang__)
#pragma clang diagnostic pop
#endif

/* CPU_REMCLOCK が 0 以下になるまで実行する。ia32() の do { exec_1step(); } while (CPU_REMCLOCK > 0); と同じ */
void
ia32_fastloop(void)
{

	do {
		if (CPU_STATSAVE.cpu_inst_default.op_32) {
			if (CPU_STATSAVE.cpu_inst_default.as_32 && CPU_STAT_SS32 && CPU_STAT_PM) {
				fast_run32();
				continue;
			}
		} else {
			if (!CPU_STATSAVE.cpu_inst_default.as_32 && !CPU_STAT_SS32) {
				fast_run16();
				continue;
			}
		}
		FAST_HOOK();
		exec_1step();
	} while (CPU_REMCLOCK > 0);
}

#endif	/* IA32_FASTLOOP */
