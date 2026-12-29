/*
 * Copyright (c) 2002-2004 NONAKA Kimihiro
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

#include "compiler.h"
#include "cpu.h"
#include "cpumem.h"


/*
 * memory access check
 */
static int MEMCALL check_limit_upstairs(descriptor_t *sdp, UINT32 offset, UINT len, BOOL is32bit);
static void MEMCALL cpu_memoryread_check(descriptor_t *sdp, UINT32 offset, UINT len, int e);
static void MEMCALL cpu_memorywrite_check(descriptor_t *sdp, UINT32 offset, UINT len, int e);

static int MEMCALL
check_limit_upstairs(descriptor_t *sdp, UINT32 offset, UINT len, BOOL is32bit)
{
	UINT32 limit;
	UINT32 end;

	__ASSERT(sdp != NULL);
	__ASSERT(len > 0);

	len--;
	end = offset + len;

	if (SEG_IS_DATA(sdp) && SEG_IS_EXPANDDOWN_DATA(sdp)) {
		/* expand-down data segment: valid offsets are limit+1 .. FFFFh (B=0) or FFFFFFFFh (B=1) */
		limit = SEG_IS_32BIT(sdp) ? 0xffffffff : 0x0000ffff;
		if (sdp->u.seg.limit >= limit) {
			goto exc;	/* no valid offset */
		}
		if (sdp->u.seg.limit == 0) {
			/*
			 *   32bit       16bit
			 * +-------+   +-------+ FFFFFFFFh
			 * |       |   |       |
			 * |       |   +  [1]  + 0000FFFFh
			 * | valid |   |       |
			 * |       |   +-------+ 0000FFFFh - len -1
			 * |       |   | valid |
			 * +-------+   +-------+ 00000001h
			 * |  [2]  |   |  [2]  |
			 * +-------+   +-------+ 00000000h
			 */
			if ((len > limit)		/* len check */
			 || (end < offset)		/* wrap check */
			 || (offset == 0)		/* [2] */
			 || (end > limit)) {		/* [1] */
				goto exc;
			}
		} else {
			/*
			 *   32bit       16bit
			 * +-------+   +-------+ FFFFFFFFh
			 * |  [2]  |   |       |
			 * +-------+   +.......+ FFFFFFFFh - len - 1
			 * |       |   |  [2]  |
			 * |       |   +.......+ 0000FFFFh
			 * | valid |   |       |
			 * |       |   +-------+ 0000FFFFh - len - 1
			 * |       |   | valid |
			 * +-------+   +-------+ seg.limit + 1
			 * |  [1]  |   |  [1]  |
			 * +-------+   +-------+ 00000000h
			 */
			if ((len > limit - sdp->u.seg.limit)	/* len check */
			 || (end < offset)			/* wrap check */
			 || (offset <= sdp->u.seg.limit)	/* [1] */
			 || (end > limit)) {			/* [2] */
				goto exc;
			}
		}
	} else {
		/* expand-up data or code segment */
		if (sdp->u.seg.limit == 0xffffffff) {
			/*
			 *  16/32bit
			 * +-------+ FFFFFFFFh
			 * |       |
			 * |       |
			 * | valid |
			 * |       |
			 * |       |
			 * +-------+ 00000000h
			 */
			sdp->flag |= CPU_DESC_FLAG_WHOLEADR;
		} else {
			/*
			 *  16/32bit
			 * +-------+ FFFFFFFFh
			 * |       |
			 * |       |
			 * |  [1]  |
			 * +.......+ seg.limit
			 * |       |
			 * +-------+ seg.limit - len - 1
			 * | valid |
			 * +-------+ 00000000h
			 */
			if ((len > sdp->u.seg.limit)		/* len check */
			 || (end < offset)			/* wrap check */
			 || (end > sdp->u.seg.limit)) {		/* [1] */
				goto exc;
			}
		}
	}
	return 1;	/* Ok! */

exc:
	VERBOSE(("check_limit_upstairs: check failure: offset = 0x%08x, len = %d", offset, len + 1));
#if defined(DEBUG)
	segdesc_dump(sdp);
#endif
	return 0;
}

static void MEMCALL
cpu_memoryread_check(descriptor_t *sdp, UINT32 offset, UINT len, int e)
{

	__ASSERT(sdp != NULL);
	__ASSERT(len > 0);

	if (!SEG_IS_VALID(sdp)) {
		e = GP_EXCEPTION;
		goto exc;
	}
	if (!SEG_IS_PRESENT(sdp)
	 || SEG_IS_SYSTEM(sdp)
	 || (SEG_IS_CODE(sdp) && !SEG_IS_READABLE_CODE(sdp))) {
		goto exc;
	}

	switch (sdp->type) {
	case 0:	 case 1:	/* ro */
	case 2:  case 3:	/* rw */
	case 4:  case 5:	/* ro (expand down) */
	case 6:  case 7:	/* rw (expand down) */
	case 10: case 11:	/* rx */
	case 14: case 15:	/* rxc */
		if (!check_limit_upstairs(sdp, offset, len, SEG_IS_32BIT(sdp)))
			goto exc;
		break;

	default:
		goto exc;
	}
	sdp->flag |= CPU_DESC_FLAG_READABLE;
	return;

exc:
	VERBOSE(("cpu_memoryread_check: check failure: offset = 0x%08x, len = %d", offset, len));
#if defined(DEBUG)
	segdesc_dump(sdp);
#endif
	EXCEPTION(e, 0);
}

static void MEMCALL
cpu_memorywrite_check(descriptor_t *sdp, UINT32 offset, UINT len, int e)
{

	__ASSERT(sdp != NULL);
	__ASSERT(len > 0);

	if (!SEG_IS_VALID(sdp)) {
		e = GP_EXCEPTION;
		goto exc;
	}
	if (!SEG_IS_PRESENT(sdp)
	 || SEG_IS_SYSTEM(sdp)
	 || SEG_IS_CODE(sdp)
	 || (SEG_IS_DATA(sdp) && !SEG_IS_WRITABLE_DATA(sdp))) {
		goto exc;
	}

	switch (sdp->type) {
	case 2: case 3:	/* rw */
	case 6: case 7:	/* rw (expand down) */
		if (!check_limit_upstairs(sdp, offset, len, SEG_IS_32BIT(sdp)))
			goto exc;
		break;

	default:
		goto exc;
	}
	sdp->flag |= CPU_DESC_FLAG_WRITABLE | CPU_DESC_FLAG_READABLE;
	return;

exc:
	VERBOSE(("cpu_memorywrite_check: check failure: offset = 0x%08x, len = %d", offset, len));
#if defined(DEBUG)
	segdesc_dump(sdp);
#endif
	EXCEPTION(e, 0);
}

void MEMCALL
cpu_stack_push_check(UINT16 s, descriptor_t *sdp, UINT32 sp, UINT len,
    BOOL is32bit)
{
	UINT32 limit;
	UINT32 start;
	UINT32 top, upper, seglimit;

	__ASSERT(sdp != NULL);
	__ASSERT(len > 0);

	len--;

	if (!SEG_IS_VALID(sdp)
	 || !SEG_IS_PRESENT(sdp)
	 || SEG_IS_SYSTEM(sdp)
	 || SEG_IS_CODE(sdp)
	 || !SEG_IS_WRITABLE_DATA(sdp)) {
		goto exc;
	}

	/*
	 * The bytes written are top (= sp - 1) down to start (= sp - len), both
	 * wrapped to the stack size. Intel SDM: #SS(0) if any of them is outside
	 * the stack segment limit.
	 */
	limit = is32bit ? 0xffffffff : 0x0000ffff;
	top = (sp - 1) & limit;
	start = (top - len) & limit;

	if (SEG_IS_EXPANDDOWN_DATA(sdp)) {
		/* expand-down stack: valid offsets are seg.limit + 1 .. upper */
		upper = SEG_IS_32BIT(sdp) ? 0xffffffff : 0x0000ffff;
		if ((sdp->u.seg.limit >= upper)			/* no valid offset */
		 || (len > upper - sdp->u.seg.limit)		/* len check */
		 || (start > top)				/* wrap check */
		 || (start <= sdp->u.seg.limit)		/* below the limit */
		 || (top > upper)) {				/* above the top */
			goto exc;
		}
	} else {
		/* expand-up stack: valid offsets are 0 .. seg.limit */
		seglimit = sdp->u.seg.limit;
		if (seglimit > limit) {
			seglimit = limit;
		}
		if (seglimit == 0xffffffff) {
			sdp->flag |= CPU_DESC_FLAG_WHOLEADR;
		} else if (seglimit != limit) {
			if ((len > seglimit)			/* len check */
			 || (start > top)			/* wrap check */
			 || (top > seglimit)) {		/* above the limit */
				goto exc;
			}
		}
	}
	return;

exc:
	VERBOSE(("cpu_stack_push_check: check failure: selector = 0x%04x, sp = 0x%08x, len = %d", s, sp, len));
#if defined(DEBUG)
	segdesc_dump(sdp);
#endif
	EXCEPTION(SS_EXCEPTION, s & 0xfffc);
}

/*
 * ENTER: the final stack pointer must be writable (Intel SDM ENTER: #SS(0)
 * when it is outside the stack segment limit, #PF when the page is not
 * present or not writable). Nothing is written.
 */
void MEMCALL
cpu_stack_write_check(UINT32 sp, UINT len)
{
	descriptor_t *sdp;
	UINT32 laddr;
	UINT remain;

	sdp = &CPU_SS_DESC;
	if (CPU_STAT_PM && !(sdp->flag & CPU_DESC_FLAG_WHOLEADR)) {
		if (!check_limit_upstairs(sdp, sp, len, SEG_IS_32BIT(sdp))) {
			VERBOSE(("cpu_stack_write_check: check failure: sp = 0x%08x, len = %d", sp, len));
			EXCEPTION(SS_EXCEPTION, 0);
		}
	}
	laddr = sdp->u.seg.segbase + sp;
	(void)laddr_to_paddr(laddr, CPU_PAGE_WRITE_DATA | CPU_STAT_USER_MODE);
	remain = CPU_PAGE_SIZE - (laddr & CPU_PAGE_MASK);
	if (remain < len) {
		/* the bytes cross a page boundary: the next page must be writable too */
		(void)laddr_to_paddr(laddr + remain, CPU_PAGE_WRITE_DATA | CPU_STAT_USER_MODE);
	}
}

void MEMCALL
cpu_stack_pop_check(UINT16 s, descriptor_t *sdp, UINT32 sp, UINT len,
    BOOL is32bit)
{

	__ASSERT(sdp != NULL);
	__ASSERT(len > 0);

	if (!SEG_IS_VALID(sdp)
	 || !SEG_IS_PRESENT(sdp)
	 || SEG_IS_SYSTEM(sdp)
	 || SEG_IS_CODE(sdp)
	 || !SEG_IS_WRITABLE_DATA(sdp)) {
		goto exc;
	}

	if (!check_limit_upstairs(sdp, sp, len, is32bit))
		goto exc;
	return;

exc:
	VERBOSE(("cpu_stack_pop_check: check failure: selector = 0x%04x, sp = 0x%08x, len = %d", s, sp, len));
#if defined(DEBUG)
	segdesc_dump(sdp);
#endif
	EXCEPTION(SS_EXCEPTION, s & 0xfffc);
}


/*
 * code fetch
 */
#if defined(IA32_TLB_HOSTPTR)	/* ANDROID-TLB: the inline versions in paging.h fall back to these */
#define	cpu_codefetch	cpu_codefetch_slow
#define	cpu_codefetch_w	cpu_codefetch_w_slow
#define	cpu_codefetch_d	cpu_codefetch_d_slow
#endif

UINT8 MEMCALL
cpu_codefetch(UINT32 offset)
{
	const int ucrw = CPU_PAGE_READ_CODE | CPU_UCRW_USER;
	descriptor_t *sdp;
	UINT32 addr;

	sdp = &CPU_CS_DESC;
	addr = sdp->u.seg.segbase + offset;

	if (!CPU_STAT_PM) {
		TLB_FAST_IDENTITY(addr);
		return cpu_memoryread(addr);
	}
	if (offset <= sdp->u.seg.limit)
		return cpu_lmemoryread(addr, ucrw);

	EXCEPTION(GP_EXCEPTION, 0);
	return 0;	/* compiler happy */
}

UINT16 MEMCALL
cpu_codefetch_w(UINT32 offset)
{
	const int ucrw = CPU_PAGE_READ_CODE | CPU_UCRW_USER;
	descriptor_t *sdp;
	UINT32 addr;

	sdp = &CPU_CS_DESC;
	addr = sdp->u.seg.segbase + offset;

	if (!CPU_STAT_PM) {
		TLB_FAST_IDENTITY(addr);
		return cpu_memoryread_w(addr);
	}
	if (offset <= sdp->u.seg.limit - 1)
		return cpu_lmemoryread_w(addr, ucrw);

	EXCEPTION(GP_EXCEPTION, 0);
	return 0;	/* compiler happy */
}

UINT32 MEMCALL
cpu_codefetch_d(UINT32 offset)
{
	const int ucrw = CPU_PAGE_READ_CODE | CPU_UCRW_USER;
	descriptor_t *sdp;
	UINT32 addr;

	sdp = &CPU_CS_DESC;
	addr = sdp->u.seg.segbase + offset;

	if (!CPU_STAT_PM) {
		TLB_FAST_IDENTITY(addr);
		return cpu_memoryread_d(addr);
	}

	if (offset <= sdp->u.seg.limit - 3)
		return cpu_lmemoryread_d(addr, ucrw);

	EXCEPTION(GP_EXCEPTION, 0);
	return 0;	/* compiler happy */
}

#if defined(IA32_TLB_HOSTPTR)
#undef	cpu_codefetch
#undef	cpu_codefetch_w
#undef	cpu_codefetch_d

/*
 * ANDROID-TLB: 命令の読み込みの近道 (paging.h) で、範囲の外だったとき。ページが普通の RAM なら、新しい範囲を覚える
 */
struct codefetch_window ia32_codefetch;

static void
codefetch_remember(UINT32 offset, const UINT8 *ptr)
{
	const UINT32 inpage = (CPU_CS_DESC.u.seg.segbase + offset) & CPU_PAGE_MASK;
	const UINT32 back = min(inpage, offset);
	const UINT32 rest = CPU_CS_DESC.u.seg.limit - (offset - back);	/* offset <= limit は確認済み */
	UINT32 len;

	len = CPU_PAGE_SIZE - (inpage - back);
	if (rest < len)
		len = rest + 1;
	ia32_codefetch.start = offset - back;
	ia32_codefetch.host = ptr - back;
	ia32_codefetch.len_b = len;
	ia32_codefetch.len_w = len - 1;
	ia32_codefetch.len_d = (len > 3) ? (len - 3) : 0;
}

/* ANDROID-FAST: offset の命令を直接読める範囲を ia32_codefetch に入れる。近道が無ければ FALSE */
BOOL MEMCALL
cpu_codefetch_locate(UINT32 offset)
{
	const UINT8 *ptr;

	if ((offset - ia32_codefetch.start) < ia32_codefetch.len_b)
		return TRUE;
	if (offset <= CPU_CS_DESC.u.seg.limit) {
		ptr = tlb_hostptr(CPU_CS_DESC.u.seg.segbase + offset, CPU_PAGE_READ_CODE | CPU_UCRW_USER, 1);
		if (ptr != NULL) {
			codefetch_remember(offset, ptr);
			return TRUE;
		}
	}
	return FALSE;
}

UINT8 MEMCALL
cpu_codefetch_miss(UINT32 offset)
{
	const UINT8 *ptr;

	if (offset <= CPU_CS_DESC.u.seg.limit) {
		ptr = tlb_hostptr(CPU_CS_DESC.u.seg.segbase + offset, CPU_PAGE_READ_CODE | CPU_UCRW_USER, 1);
		if (ptr != NULL) {
			codefetch_remember(offset, ptr);
			return *ptr;
		}
	}
	return cpu_codefetch_slow(offset);
}

UINT16 MEMCALL
cpu_codefetch_w_miss(UINT32 offset)
{
	const UINT8 *ptr;

	if (offset <= CPU_CS_DESC.u.seg.limit - 1) {
		ptr = tlb_hostptr(CPU_CS_DESC.u.seg.segbase + offset, CPU_PAGE_READ_CODE | CPU_UCRW_USER, 2);
		if (ptr != NULL) {
			codefetch_remember(offset, ptr);
			return LOADINTELWORD(ptr);
		}
	}
	return cpu_codefetch_w_slow(offset);
}

UINT32 MEMCALL
cpu_codefetch_d_miss(UINT32 offset)
{
	const UINT8 *ptr;

	if (offset <= CPU_CS_DESC.u.seg.limit - 3) {
		ptr = tlb_hostptr(CPU_CS_DESC.u.seg.segbase + offset, CPU_PAGE_READ_CODE | CPU_UCRW_USER, 4);
		if (ptr != NULL) {
			codefetch_remember(offset, ptr);
			return LOADINTELDWORD(ptr);
		}
	}
	return cpu_codefetch_d_slow(offset);
}
#endif

/*
 * additional physical address memory access functions
 */
UINT64 MEMCALL
cpu_memoryread_q(UINT32 paddr)
{
	UINT64 value;

	value = cpu_memoryread_d(paddr);
	value += (UINT64)cpu_memoryread_d(paddr + 4) << 32;

	return value;
}

void MEMCALL
cpu_memorywrite_q(UINT32 paddr, UINT64 value)
{

	cpu_memorywrite_d(paddr, (UINT32)value);
	cpu_memorywrite_d(paddr + 4, (UINT32)(value >> 32));
}

REG80 MEMCALL
cpu_memoryread_f(UINT32 paddr)
{
	REG80 value;
	int i;

	for (i = 0; i < (int)sizeof(REG80); ++i) {
		value.b[i] = cpu_memoryread(paddr + i);
	}
	return value;
}

void MEMCALL
cpu_memorywrite_f(UINT32 paddr, const REG80 *value)
{
	int i;

	for (i = 0; i < (int)sizeof(REG80); ++i) {
		cpu_memorywrite(paddr + i, value->b[i]);
	}
}

/*
 * virtual address memory access functions
 */
#define	CHOOSE_EXCEPTION(sreg) \
	(((sreg) == CPU_SS_INDEX) ? SS_EXCEPTION : GP_EXCEPTION)

#if defined(IA32_TLB_HOSTPTR)
/* ANDROID-TLB: リアル モードでもページングは無効なので、cpu_lmemory* の近道がそのまま使える */
#define	cpu_real_memoryread_b(a)	cpu_lmemoryread_b((a), CPU_PAGE_READ_DATA)
#define	cpu_real_memoryread_w(a)	cpu_lmemoryread_w((a), CPU_PAGE_READ_DATA)
#define	cpu_real_memoryread_d(a)	cpu_lmemoryread_d((a), CPU_PAGE_READ_DATA)
#define	cpu_real_memorywrite_b(a,v)	cpu_lmemorywrite_b((a), (v), CPU_PAGE_WRITE_DATA)
#define	cpu_real_memorywrite_w(a,v)	cpu_lmemorywrite_w((a), (v), CPU_PAGE_WRITE_DATA)
#define	cpu_real_memorywrite_d(a,v)	cpu_lmemorywrite_d((a), (v), CPU_PAGE_WRITE_DATA)
#else
#define	cpu_real_memoryread_b		cpu_memoryread_b
#define	cpu_real_memoryread_w		cpu_memoryread_w
#define	cpu_real_memoryread_d		cpu_memoryread_d
#define	cpu_real_memorywrite_b		cpu_memorywrite_b
#define	cpu_real_memorywrite_w		cpu_memorywrite_w
#define	cpu_real_memorywrite_d		cpu_memorywrite_d
#endif
#define	cpu_real_memoryread_q		cpu_memoryread_q
#define	cpu_real_memoryread_f		cpu_memoryread_f
#define	cpu_real_memorywrite_q		cpu_memorywrite_q
#define	cpu_real_memorywrite_f		cpu_memorywrite_f

#include "cpu_mem.mcr"

DECLARE_VIRTUAL_ADDRESS_MEMORY_RW_FUNCTIONS(b, UINT8, 1)
DECLARE_VIRTUAL_ADDRESS_MEMORY_RMW_FUNCTIONS(b, UINT8, 1)
DECLARE_VIRTUAL_ADDRESS_MEMORY_RW_FUNCTIONS(w, UINT16, 2)
DECLARE_VIRTUAL_ADDRESS_MEMORY_RMW_FUNCTIONS(w, UINT16, 2)
DECLARE_VIRTUAL_ADDRESS_MEMORY_RW_FUNCTIONS(d, UINT32, 4)
DECLARE_VIRTUAL_ADDRESS_MEMORY_RMW_FUNCTIONS(d, UINT32, 4)
DECLARE_VIRTUAL_ADDRESS_MEMORY_RW_FUNCTIONS(q, UINT64, 8)

REG80 MEMCALL
cpu_vmemoryread_f(int idx, UINT32 offset)
{
	descriptor_t *sdp;
	UINT32 addr;
	int exc;

	__ASSERT((unsigned int)idx < CPU_SEGREG_NUM);

	sdp = &CPU_STAT_SREG(idx);
	addr = sdp->u.seg.segbase + offset;

	if (!CPU_STAT_PM)
		return cpu_memoryread_f(addr);

	if (!SEG_IS_VALID(sdp)) {
		exc = GP_EXCEPTION;
		goto err;
	}
	if (!(sdp->flag & CPU_DESC_FLAG_READABLE)) {
		cpu_memoryread_check(sdp, offset, 10, CHOOSE_EXCEPTION(idx));
	} else if (!(sdp->flag & CPU_DESC_FLAG_WHOLEADR)) {
		if (!check_limit_upstairs(sdp, offset, 10, SEG_IS_32BIT(sdp)))
			goto range_failure;
	} 
	return cpu_lmemoryread_f(addr, CPU_PAGE_READ_DATA | CPU_STAT_USER_MODE);

range_failure:
	VERBOSE(("cpu_vmemoryread_f: type = %d, offset = %08x, limit = %08x", sdp->type, offset, sdp->u.seg.limit));
	exc = CHOOSE_EXCEPTION(idx);
err:
	EXCEPTION(exc, 0);
	{
		REG80 dummy;
		memset(&dummy, 0, sizeof(dummy));
		return dummy;	/* compiler happy */
	}
}

void MEMCALL
cpu_vmemorywrite_f(int idx, UINT32 offset, const REG80 *value)
{
	descriptor_t *sdp;
	UINT32 addr;
	int exc;

	__ASSERT((unsigned int)idx < CPU_SEGREG_NUM);

	sdp = &CPU_STAT_SREG(idx);
	addr = sdp->u.seg.segbase + offset;

	if (!CPU_STAT_PM) {
		cpu_memorywrite_f(addr, value);
		return;
	}

	if (!SEG_IS_VALID(sdp)) {
		exc = GP_EXCEPTION;
		goto err;
	}
	if (!(sdp->flag & CPU_DESC_FLAG_WRITABLE)) {
		cpu_memorywrite_check(sdp, offset, 10, CHOOSE_EXCEPTION(idx));
	} else if (!(sdp->flag & CPU_DESC_FLAG_WHOLEADR)) {
		if (!check_limit_upstairs(sdp, offset, 10, SEG_IS_32BIT(sdp)))
			goto range_failure;
	}
	cpu_lmemorywrite_f(addr, value, CPU_PAGE_WRITE_DATA | CPU_STAT_USER_MODE);
	return;

range_failure:
	VERBOSE(("cpu_vmemorywrite_f: type = %d, offset = %08x, limit = %08x", sdp->type, offset, sdp->u.seg.limit));
	exc = CHOOSE_EXCEPTION(idx);
err:
	EXCEPTION(exc, 0);
}
