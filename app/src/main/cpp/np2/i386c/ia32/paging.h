/*
 * Copyright (c) 2003 NONAKA Kimihiro
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef	IA32_CPU_PAGING_H__
#define	IA32_CPU_PAGING_H__

#ifdef __cplusplus
extern "C" {
#endif

/*
 * ページ・ディレクトリ・エントリ (4K バイトページ使用時)
 *
 *  31                                    12 11   9 8  7 6 5  4   3   2   1  0 
 * +----------------------------------------+------+-+--+-+-+---+---+---+---+-+
 * |   ページ・テーブルのベース・アドレス   |使用可|G|PS|-|A|PCD|PWT|U/S|R/W|P|
 * +----------------------------------------+------+-+--+-+-+---+---+---+---+-+
 *                                              |   |  | | |  |   |   |   |  |
 * 9-11: システム・プログラマが使用可能 --------+   |  | | |  |   |   |   |  |
 *    8: グローバル・ページ(無視される) ------------+  | | |  |   |   |   |  |
 *    7: ページ・サイズ (0 = 4k バイトページ) ---------+ | |  |   |   |   |  |
 *    6: 予約 (-) ---------------------------------------+ |  |   |   |   |  |
 *    5: アクセス -----------------------------------------+  |   |   |   |  |
 *    4: キャッシュ無効 --------------------------------------+   |   |   |  |
 *    3: ライトスルー --------------------------------------------+   |   |  |
 *    2: ユーザ／スーパバイザ (0 = スーパバイザ) ---------------------+   |  |
 *    1: 読み取り／書き込み (0 = 読み取りのみ) ---------------------------+  |
 *    0: ページ存在 ---------------------------------------------------------+
 */
#define	CPU_PDE_BASEADDR_MASK	0xfffff000
#define	CPU_PDE_GLOBAL_PAGE	(1 << 8)
#define	CPU_PDE_PAGE_SIZE	(1 << 7)
#define	CPU_PDE_DIRTY		(1 << 6)
#define	CPU_PDE_ACCESS		(1 << 5)
#define	CPU_PDE_CACHE_DISABLE	(1 << 4)
#define	CPU_PDE_WRITE_THROUGH	(1 << 3)
#define	CPU_PDE_USER_MODE	(1 << 2)
#define	CPU_PDE_WRITABLE	(1 << 1)
#define	CPU_PDE_PRESENT		(1 << 0)

/*
 * ページ・ディレクトリ・エントリ (4M バイトページ使用時)
 * 
 *  31                        22 21       12 11   9 8  7 6 5  4   3   2   1  0 
 * +----------------------------+-----------+------+-+--+-+-+---+---+---+---+-+
 * |ページテーブルの物理アドレス|  予約済み |使用可|G|PS|D|A|PCD|PWT|U/S|R/W|P|
 * +----------------------------+-----------+------+-+--+-+-+---+---+---+---+-+
 *                                              |   |  | | |  |   |   |   |  |
 * 9-11: システム・プログラマが使用可能 --------+   |  | | |  |   |   |   |  |
 *    8: グローバル・ページ ------------------------+  | | |  |   |   |   |  |
 *    7: ページ・サイズ (1 = 4M バイトページ) ---------+ | |  |   |   |   |  |
 *    6: ダーティ ---------------------------------------+ |  |   |   |   |  |
 *    5: アクセス -----------------------------------------+  |   |   |   |  |
 *    4: キャッシュ無効 --------------------------------------+   |   |   |  |
 *    3: ライトスルー --------------------------------------------+   |   |  |
 *    2: ユーザ／スーパバイザ (0 = スーパバイザ) ---------------------+   |  |
 *    1: 読み取り／書き込み (0 = 読み取りのみ) ---------------------------+  |
 *    0: ページ存在 ---------------------------------------------------------+
 */
#define	CPU_PDE_4M_BASEADDR_MASK	0xffc00000
#define	CPU_PDE_4M_GLOBAL_PAGE		(1 << 8)
#define	CPU_PDE_4M_PAGE_SIZE		(1 << 7)
#define	CPU_PDE_4M_DIRTY		(1 << 6)
#define	CPU_PDE_4M_ACCESS		(1 << 5)
#define	CPU_PDE_4M_CACHE_DISABLE	(1 << 4)
#define	CPU_PDE_4M_WRITE_THROUGH	(1 << 3)
#define	CPU_PDE_4M_USER_MODE		(1 << 2)
#define	CPU_PDE_4M_WRITABLE		(1 << 1)
#define	CPU_PDE_4M_PRESENT		(1 << 0)

/*
 * ページ・テーブル・エントリ (4k バイト・ページ)
 *
 *  31                                    12 11   9 8 7 6 5  4   3   2   1  0 
 * +----------------------------------------+------+-+-+-+-+---+---+---+---+-+
 * |        ページのベース・アドレス        |使用可|G|-|D|A|PCD|PWT|U/S|R/W|P|
 * +----------------------------------------+------+-+-+-+-+---+---+---+---+-+
 *                                              |   | | | |  |   |   |   |  |
 *  9-11: システム・プログラマが使用可能 -------+   | | | |  |   |   |   |  |
 *     8: グローバル・ページ -----------------------+ | | |  |   |   |   |  |
 *     7: 予約 (-) -----------------------------------+ | |  |   |   |   |  |
 *     6: ダーティ -------------------------------------+ |  |   |   |   |  |
 *     5: アクセス ---------------------------------------+  |   |   |   |  |
 *     4: キャッシュ無効 ------------------------------------+   |   |   |  |
 *     3: ライトスルー ------------------------------------------+   |   |  |
 *     2: ユーザ／スーパバイザ (0 = スーパバイザ) -------------------+   |  |
 *     1: 読み取り／書き込み (0 = 読み取りのみ) -------------------------+  |
 *     0: ページ存在 -------------------------------------------------------+
 */
#define	CPU_PTE_BASEADDR_MASK	0xfffff000
#define	CPU_PTE_GLOBAL_PAGE	(1 << 8)
#define	CPU_PTE_PAGE_SIZE	(1 << 7)
#define	CPU_PTE_DIRTY		(1 << 6)
#define	CPU_PTE_ACCESS		(1 << 5)
#define	CPU_PTE_CACHE_DISABLE	(1 << 4)
#define	CPU_PTE_WRITE_THROUGH	(1 << 3)
#define	CPU_PTE_USER_MODE	(1 << 2)
#define	CPU_PTE_WRITABLE	(1 << 1)
#define	CPU_PTE_PRESENT		(1 << 0)

#define CPU_PAGE_SIZE      	 0x1000
#define CPU_PAGE_MASK       	(CPU_PAGE_SIZE - 1)

/* ucrw */
#define	CPU_PAGE_WRITE		(1 << 0)
#define	CPU_PAGE_CODE		(1 << 1)
#define	CPU_PAGE_DATA		(1 << 2)
#define	CPU_PAGE_USER_MODE	(1 << 3)	/* == CPU_MODE_USER */
#define	CPU_PAGE_READ_CODE	(CPU_PAGE_CODE)
#define	CPU_PAGE_READ_DATA	(CPU_PAGE_DATA)
#define	CPU_PAGE_WRITE_DATA	(CPU_PAGE_WRITE|CPU_PAGE_DATA)

UINT8 MEMCALL cpu_memory_access_la_RMW_b(UINT32 laddr, UINT32 (CPUCALL *func)(UINT32, void *), void *arg);
UINT16 MEMCALL cpu_memory_access_la_RMW_w(UINT32 laddr, UINT32 (CPUCALL *func)(UINT32, void *), void *arg);
UINT32 MEMCALL cpu_memory_access_la_RMW_d(UINT32 laddr, UINT32 (CPUCALL *func)(UINT32, void *), void *arg);
UINT8 MEMCALL cpu_linear_memory_read_b(UINT32 laddr, int ucrw);
UINT16 MEMCALL cpu_linear_memory_read_w(UINT32 laddr, int ucrw);
UINT32 MEMCALL cpu_linear_memory_read_d(UINT32 laddr, int ucrw);
UINT64 MEMCALL cpu_linear_memory_read_q(UINT32 laddr, int ucrw);
REG80 MEMCALL cpu_linear_memory_read_f(UINT32 laddr, int ucrw);
void MEMCALL cpu_linear_memory_write_b(UINT32 laddr, UINT8 value, int ucrw);
void MEMCALL cpu_linear_memory_write_w(UINT32 laddr, UINT16 value, int ucrw);
void MEMCALL cpu_linear_memory_write_d(UINT32 laddr, UINT32 value, int ucrw);
void MEMCALL cpu_linear_memory_write_q(UINT32 laddr, UINT64 value, int ucrw);
void MEMCALL cpu_linear_memory_write_f(UINT32 laddr, const REG80 *value, int ucrw);

/*
 * TLB
 */
struct tlb_entry {
	UINT32	tag;	/* linear address */
#define	TLB_ENTRY_TAG_VALID		(1 << 0)
/*	pde & pte & CPU_PTE_WRITABLE	(1 << 1)	*/
/*	pde & pte & CPU_PTE_USER_MODE	(1 << 2)	*/
#define	TLB_ENTRY_TAG_DIRTY		CPU_PTE_DIRTY		/* (1 << 6) */
#define	TLB_ENTRY_TAG_GLOBAL		CPU_PTE_GLOBAL_PAGE	/* (1 << 8) */
#define	TLB_ENTRY_TAG_MAX_SHIFT		12
	UINT32	paddr;	/* physical address */
};

#define	NTLB		2	/* 0: DTLB, 1: ITLB */
#define	NENTRY		(1 << 6)
#define	TLB_ENTRY_SHIFT	12
#define	TLB_ENTRY_MASK	(NENTRY - 1)

typedef struct {
	struct tlb_entry entry[NENTRY];
} tlb_t;

/* CPU_STAT_USER_MODE は 0 か CPU_PAGE_USER_MODE。ほかのビットが無いことをコンパイラに知らせる */
#define	CPU_UCRW_USER		(CPU_STAT_USER_MODE & CPU_PAGE_USER_MODE)

/* page_access: paging.c の「メモリアクセス/PxE/CPL/CR0 とページアクセス権の関係」の表 */
#define	CPU_PAGE_ACCESS_BITS	0xd0ddd0ff

#if defined(IA32_TLB_HOSTPTR)
/*
 * ANDROID-TLB: TLB に当たり、ページが普通の RAM なら、関数を呼ばずにその場所を直接読み書きする。
 * 使えないとき (TLB に無い、許可が無い、まだダーティでない、RAM でない、ページをまたぐ) は NULL を返し、
 * 呼ぶ側は元の関数に進む。例外・アクセス ビット・ダーティ ビット・TLB の入れ替えは、元の関数だけが行う。
 * 場所を覚える条件と、忘れさせる場面は README-ANDROID.txt に書いた
 */
extern tlb_t ia32_tlb[NTLB];

/*
 * 引くのを速くするための写し。許可・ダーティ・RAM かどうかを TLB に入れるときに先に調べておき、許される使い方の
 * tag だけにページの番地を入れる。だめなときは TLB_FAST_NONE (下位 12 ビットが 0 でないので、どの番地とも合わない)。
 * tag の番号は bit0 = ユーザー モード、bit1 = 書き込み
 */
struct tlb_fast_entry {
	UINT32	tag[4];
	UINT8	*host;	/* ページの先頭のホスト側の場所 */
	UINT32	vram;	/* ANDROID-VRAM: ウィンドウアクセラレータの VRAM (か、その窓かもしれない所) なら 1 */
	UINT32	pad[(16 - sizeof(UINT8 *)) / 4 - 1];	/* 32 バイトにそろえる */
};
#define	TLB_FAST_NONE		1
/* ANDROID-VRAM: 場所だけを忘れたもの。TLB に当たれば、元の関数を通ったときに覚え直す。どの番地とも合わないのは NONE と同じ */
#define	TLB_FAST_STALE		3
extern struct tlb_fast_entry ia32_tlb_fast[NTLB][NENTRY];

/* ページングが無効なとき: リニア アドレスがそのまま物理アドレスなので、普通の RAM なら同じ表に覚える */
void MEMCALL tlb_fast_identity(UINT32 laddr);

void tlb_drop_hostptr(void);
/* ANDROID-VRAM: VRAM の場所だけを忘れる (Cirrus の状態が変わったとき)。書き込みの近道だけを外す (画面を作ったとき) */
void tlb_drop_vram(void);
void tlb_protect_vram(void);
#if defined(IA32_TLB_HOSTPTR_VERIFY)
void MEMCALL tlb_verify_hostptr(UINT32 laddr, int ucrw, const UINT8 *ptr);
#endif

STATIC_INLINE UINT8 * MEMCALL
tlb_hostptr(UINT32 laddr, int ucrw, UINT length)
{
	const struct tlb_fast_entry *ep;
	UINT8 *ptr;

	ep = &ia32_tlb_fast[(ucrw & CPU_PAGE_CODE) ? 1 : 0][(laddr >> TLB_ENTRY_SHIFT) & TLB_ENTRY_MASK];
	/* 最後のバイトの番地で比べる。ページをまたぐと、別のページの番地になるので合わない */
	if (ep->tag[((ucrw & CPU_PAGE_WRITE) << 1) | ((ucrw & CPU_PAGE_USER_MODE) >> 3)]
	    != ((laddr + length - 1) & ~(UINT32)CPU_PAGE_MASK))
		return NULL;
	if (ep->host == NULL)
		__builtin_unreachable();	/* tag が合うのは、場所を覚えたときだけ */
	ptr = ep->host + (laddr & CPU_PAGE_MASK);
#if defined(IA32_TLB_HOSTPTR_VERIFY)
	tlb_verify_hostptr(laddr, ucrw, ptr);
#endif
	return ptr;
}
/* VRAM・ROM などは覚えられないので、呼ばない */
#define	TLB_FAST_IDENTITY(laddr) \
do { \
	if (((laddr) < 0xa0000) || ((laddr) >= 0x100000)) \
		tlb_fast_identity(laddr); \
} while (/*CONSTCOND*/ 0)
#else
#define	TLB_FAST_IDENTITY(laddr)
#endif	/* IA32_TLB_HOSTPTR */

/*
 * linear address memory access function with TLB
 */
/* RMW */
STATIC_INLINE UINT8 MEMCALL
cpu_lmemory_RMW_b(UINT32 laddr, UINT32 (CPUCALL *func)(UINT32, void *), void *arg)
{
	UINT32 result;
	UINT8 value;

#if defined(IA32_TLB_HOSTPTR)
	{
		UINT8 *ptr = tlb_hostptr(laddr, CPU_PAGE_WRITE_DATA | CPU_UCRW_USER, 1);
		if (ptr != NULL) {
			value = *ptr;
			result = (*func)(value, arg);
			*ptr = (UINT8)result;
			return value;
		}
	}
#endif
	if (!CPU_STAT_PAGING) {
		TLB_FAST_IDENTITY(laddr);
		value = cpu_memoryread_b(laddr);
		result = (*func)(value, arg);
		cpu_memorywrite_b(laddr, (UINT8)result);
		return value;
	}
	return cpu_memory_access_la_RMW_b(laddr, func, arg);
}

STATIC_INLINE UINT16 MEMCALL
cpu_lmemory_RMW_w(UINT32 laddr, UINT32 (CPUCALL *func)(UINT32, void *), void *arg)
{
	UINT32 result;
	UINT16 value;

#if defined(IA32_TLB_HOSTPTR)
	{
		UINT8 *ptr = tlb_hostptr(laddr, CPU_PAGE_WRITE_DATA | CPU_UCRW_USER, 2);
		if (ptr != NULL) {
			value = LOADINTELWORD(ptr);
			result = (*func)(value, arg);
			STOREINTELWORD(ptr, (UINT16)result);
			return value;
		}
	}
#endif
	if (!CPU_STAT_PAGING) {
		TLB_FAST_IDENTITY(laddr);
		value = cpu_memoryread_w(laddr);
		result = (*func)(value, arg);
		cpu_memorywrite_w(laddr, (UINT16)result);
		return value;
	}
	return cpu_memory_access_la_RMW_w(laddr, func, arg);
}

STATIC_INLINE UINT32 MEMCALL
cpu_lmemory_RMW_d(UINT32 laddr, UINT32 (CPUCALL *func)(UINT32, void *), void *arg)
{
	UINT32 result;
	UINT32 value;

#if defined(IA32_TLB_HOSTPTR)
	{
		UINT8 *ptr = tlb_hostptr(laddr, CPU_PAGE_WRITE_DATA | CPU_UCRW_USER, 4);
		if (ptr != NULL) {
			value = LOADINTELDWORD(ptr);
			result = (*func)(value, arg);
			STOREINTELDWORD(ptr, result);
			return value;
		}
	}
#endif
	if (!CPU_STAT_PAGING) {
		TLB_FAST_IDENTITY(laddr);
		value = cpu_memoryread_d(laddr);
		result = (*func)(value, arg);
		cpu_memorywrite_d(laddr, result);
		return value;
	}
	return cpu_memory_access_la_RMW_d(laddr, func, arg);
}

/* read */
STATIC_INLINE UINT8 MEMCALL
cpu_lmemoryread_b(UINT32 laddr, int ucrw)
{

#if defined(IA32_TLB_HOSTPTR)
	{
		const UINT8 *ptr = tlb_hostptr(laddr, ucrw, 1);
		if (ptr != NULL)
			return *ptr;
	}
#endif
	if (!CPU_STAT_PAGING) {
		TLB_FAST_IDENTITY(laddr);
		return cpu_memoryread_b(laddr);
	}
	return cpu_linear_memory_read_b(laddr, ucrw);
}
#define	cpu_lmemoryread(a,ucrw) cpu_lmemoryread_b((a),(ucrw))

STATIC_INLINE UINT16 MEMCALL
cpu_lmemoryread_w(UINT32 laddr, int ucrw)
{

#if defined(IA32_TLB_HOSTPTR)
	{
		const UINT8 *ptr = tlb_hostptr(laddr, ucrw, 2);
		if (ptr != NULL)
			return LOADINTELWORD(ptr);
	}
#endif
	if (!CPU_STAT_PAGING) {
		TLB_FAST_IDENTITY(laddr);
		return cpu_memoryread_w(laddr);
	}
	return cpu_linear_memory_read_w(laddr, ucrw);
}

STATIC_INLINE UINT32 MEMCALL
cpu_lmemoryread_d(UINT32 laddr, int ucrw)
{

#if defined(IA32_TLB_HOSTPTR)
	{
		const UINT8 *ptr = tlb_hostptr(laddr, ucrw, 4);
		if (ptr != NULL)
			return LOADINTELDWORD(ptr);
	}
#endif
	if (!CPU_STAT_PAGING) {
		TLB_FAST_IDENTITY(laddr);
		return cpu_memoryread_d(laddr);
	}
	return cpu_linear_memory_read_d(laddr, ucrw);
}

STATIC_INLINE UINT64
cpu_lmemoryread_q(UINT32 laddr, int ucrw)
{

	if (!CPU_STAT_PAGING)
		return cpu_memoryread_q(laddr);
	return cpu_linear_memory_read_q(laddr, ucrw);
}

STATIC_INLINE REG80
cpu_lmemoryread_f(UINT32 laddr, int ucrw)
{

	if (!CPU_STAT_PAGING)
		return cpu_memoryread_f(laddr);
	return cpu_linear_memory_read_f(laddr, ucrw);
}

/* write */
STATIC_INLINE void MEMCALL
cpu_lmemorywrite_b(UINT32 laddr, UINT8 value, int ucrw)
{

#if defined(IA32_TLB_HOSTPTR)
	{
		UINT8 *ptr = tlb_hostptr(laddr, ucrw, 1);
		if (ptr != NULL) {
			*ptr = (UINT8)value;
			return;
		}
	}
#endif
	if (!CPU_STAT_PAGING) {
		TLB_FAST_IDENTITY(laddr);
		cpu_memorywrite_b(laddr, value);
		return;
	}
	cpu_linear_memory_write_b(laddr, value, ucrw);
}
#define	cpu_lmemorywrite(a,v,ucrw) cpu_lmemorywrite_b((a),(v),(ucrw))

STATIC_INLINE void MEMCALL
cpu_lmemorywrite_w(UINT32 laddr, UINT16 value, int ucrw)
{

#if defined(IA32_TLB_HOSTPTR)
	{
		UINT8 *ptr = tlb_hostptr(laddr, ucrw, 2);
		if (ptr != NULL) {
			STOREINTELWORD(ptr, (UINT16)value);
			return;
		}
	}
#endif
	if (!CPU_STAT_PAGING) {
		TLB_FAST_IDENTITY(laddr);
		cpu_memorywrite_w(laddr, value);
		return;
	}
	cpu_linear_memory_write_w(laddr, value, ucrw);
}

STATIC_INLINE void MEMCALL
cpu_lmemorywrite_d(UINT32 laddr, UINT32 value, int ucrw)
{

#if defined(IA32_TLB_HOSTPTR)
	{
		UINT8 *ptr = tlb_hostptr(laddr, ucrw, 4);
		if (ptr != NULL) {
			STOREINTELDWORD(ptr, value);
			return;
		}
	}
#endif
	if (!CPU_STAT_PAGING) {
		TLB_FAST_IDENTITY(laddr);
		cpu_memorywrite_d(laddr, value);
		return;
	}
	cpu_linear_memory_write_d(laddr, value, ucrw);
}

STATIC_INLINE void MEMCALL
cpu_lmemorywrite_q(UINT32 laddr, UINT64 value, int ucrw)
{

	if (!CPU_STAT_PAGING) {
		cpu_memorywrite_q(laddr, value);
		return;
	}
	cpu_linear_memory_write_q(laddr, value, ucrw);
}

STATIC_INLINE void MEMCALL
cpu_lmemorywrite_f(UINT32 laddr, const REG80 *value, int ucrw)
{

	if (!CPU_STAT_PAGING) {
		cpu_memorywrite_f(laddr, value);
		return;
	}
	cpu_linear_memory_write_f(laddr, value, ucrw);
}


/*
 * linear address memory access with superviser mode
 */
#define	cpu_kmemoryread(a) \
	cpu_lmemoryread((a),CPU_PAGE_READ_DATA|CPU_MODE_SUPERVISER)
#define	cpu_kmemoryread_w(a) \
	cpu_lmemoryread_w((a),CPU_PAGE_READ_DATA|CPU_MODE_SUPERVISER)
#define	cpu_kmemoryread_d(a) \
	cpu_lmemoryread_d((a),CPU_PAGE_READ_DATA|CPU_MODE_SUPERVISER)
#define	cpu_kmemorywrite(a,v) \
	cpu_lmemorywrite((a),(v),CPU_PAGE_WRITE_DATA|CPU_MODE_SUPERVISER)
#define	cpu_kmemorywrite_w(a,v) \
	cpu_lmemorywrite_w((a),(v),CPU_PAGE_WRITE_DATA|CPU_MODE_SUPERVISER)
#define	cpu_kmemorywrite_d(a,v) \
	cpu_lmemorywrite_d((a),(v),CPU_PAGE_WRITE_DATA|CPU_MODE_SUPERVISER)

/*
 * linear address memory access function
 */
void MEMCALL cpu_memory_access_la_region(UINT32 address, UINT length, int ucrw, UINT8 *data);
UINT32 MEMCALL laddr2paddr(UINT32 laddr, int ucrw);
/* ANDROID-HOSTDRV: ページフォールトにならないか (例外を起こさずに確認する。paging.c) */
int MEMCALL cpu_lmemory_probe(UINT32 laddr, int ucrw);

STATIC_INLINE UINT32 MEMCALL
laddr_to_paddr(UINT32 laddr, int ucrw)
{

	if (!CPU_STAT_PAGING)
		return laddr;
	return laddr2paddr(laddr, ucrw);
}

/*
 * TLB function
 */
void tlb_init(void);
void MEMCALL tlb_flush(BOOL allflush);
void MEMCALL tlb_flush_page(UINT32 laddr);
struct tlb_entry *MEMCALL tlb_lookup(UINT32 laddr, int ucrw);

#if defined(IA32_TLB_HOSTPTR)
/*
 * ANDROID-TLB: 命令の読み込みの近道。今の CS で、今のページのうち命令を読んでよい範囲を覚えておき、EIP がその中なら
 * 直接読む。範囲の外 (ページの移動、VRAM・ROM、例外になるもの) は cpu_codefetch_*_miss に進む。
 * 忘れさせるのは、CS の記述子か特権が変わったとき (load_cs・segdesc_init・set_cpl) と、命令用の近道の表が
 * 変わったとき (paging.c)。cpu_codefetch_forget を呼ぶ
 */
struct codefetch_window {
	UINT32	start;		/* 範囲の先頭の EIP */
	UINT32	len_b;		/* EIP - start がこれより小さければ、1 バイト読める */
	UINT32	len_w;
	UINT32	len_d;
	const UINT8 *host;	/* start の場所 */
};
extern struct codefetch_window ia32_codefetch;
#define	cpu_codefetch_forget() \
	((void)(ia32_codefetch.len_b = ia32_codefetch.len_w = ia32_codefetch.len_d = 0))
BOOL MEMCALL cpu_codefetch_locate(UINT32 offset);
UINT8 MEMCALL cpu_codefetch_miss(UINT32 offset);
UINT16 MEMCALL cpu_codefetch_w_miss(UINT32 offset);
UINT32 MEMCALL cpu_codefetch_d_miss(UINT32 offset);
#if defined(IA32_TLB_HOSTPTR_VERIFY)
#define	CODEFETCH_VERIFY(offset, length) \
	tlb_verify_codefetch((offset), (length), ia32_codefetch.host + ((offset) - ia32_codefetch.start))
void MEMCALL tlb_verify_codefetch(UINT32 offset, UINT length, const UINT8 *ptr);
#else
#define	CODEFETCH_VERIFY(offset, length)
#endif

STATIC_INLINE UINT8 MEMCALL
cpu_codefetch(UINT32 offset)
{
	const UINT32 pos = offset - ia32_codefetch.start;

	if (pos < ia32_codefetch.len_b) {
		CODEFETCH_VERIFY(offset, 1);
		return ia32_codefetch.host[pos];
	}
	return cpu_codefetch_miss(offset);
}

STATIC_INLINE UINT16 MEMCALL
cpu_codefetch_w(UINT32 offset)
{
	const UINT32 pos = offset - ia32_codefetch.start;

	if (pos < ia32_codefetch.len_w) {
		CODEFETCH_VERIFY(offset, 2);
		return LOADINTELWORD(ia32_codefetch.host + pos);
	}
	return cpu_codefetch_w_miss(offset);
}

STATIC_INLINE UINT32 MEMCALL
cpu_codefetch_d(UINT32 offset)
{
	const UINT32 pos = offset - ia32_codefetch.start;

	if (pos < ia32_codefetch.len_d) {
		CODEFETCH_VERIFY(offset, 4);
		return LOADINTELDWORD(ia32_codefetch.host + pos);
	}
	return cpu_codefetch_d_miss(offset);
}

#endif	/* IA32_TLB_HOSTPTR */

#ifdef __cplusplus
}
#endif

#endif	/* !IA32_CPU_PAGING_H__ */
