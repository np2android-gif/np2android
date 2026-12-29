/*
 * ANDROID-FAST: ループの本体。fastloop.c から、FAST_AS (アドレスとスタックの大きさ、いつものオペランドの大きさ) を
 * 32 と 16 にして 2 回読み込む。命令 1 つが関数 1 つで、終わりで次の命令の関数へ戻らずに進む (musttail)。
 * 命令は fastops.mcr にあり、表は 3 つ:
 *   optbl: 前置きなし、optbl_o: 前置き 66h (もう一方の大きさ)、optbl_s: セグメントの前置きつき。
 * 0F の後の 2 バイト目は、それぞれの表 (op2tbl*) を引く
 */

#define	FAST_CAT_(a,b)	a##b
#define	FAST_CAT(a,b)	FAST_CAT_(a,b)
#define	FL(n)		FAST_CAT(n##_, FAST_AS)		/* 命令の関数の名前 */
#define	CTX		FAST_CAT(fast_ctx, FAST_AS)

/* 命令の関数の始めと終わり。OPBEG2 は 0F の後の命令。CUR = 今の命令の先頭 (前置きも含む) */
#define	OPBEG_(name, skip) \
static void \
name(FAST_ARGS) \
{ \
	const UINT8 * const p0 = p - (skip); \
	UINT32 ea, seg; \
	FAST_LOCALS \
	(void)p0; (void)ea; (void)seg;
#define	OPEND	}
#define	GO(n)		MUSTTAIL return FL(n)(FAST_PASS)
#define	GOTO_AT(n)	do { fl->cur = CUR; GO(n); } while (/*CONSTCOND*/ 0)
#define	GOTO_SLOW	GOTO_AT(slow)
#if defined(__aarch64__)
#define	GOTO_TBL(t)	do { op = *p++; MUSTTAIL return fl->t[op](FAST_PASS); } while (/*CONSTCOND*/ 0)
#else
#define	GOTO_TBL(t)	do { const UINT32 __op = *p++; MUSTTAIL return fl->t[__op](FAST_PASS); } while (/*CONSTCOND*/ 0)
#endif

#if FAST_AS == 32
#define	SPREG		CPU_ESP
#define	EIPMASK(v)	(v)
#define	CXREG		CPU_ECX
#define	SIREG		CPU_ESI
#define	DIREG		CPU_EDI
#define	SEGCHECK(sdp, off, len, need) \
	if (UNLIKELY(((sdp)->flag & ((need) | CPU_DESC_FLAG_WHOLEADR)) != ((need) | CPU_DESC_FLAG_WHOLEADR))) { \
		if (!fast_seg_ok((sdp), (off), (len), (need))) \
			GOTO_SLOW; \
	}
#else
#define	SPREG		CPU_SP
#define	EIPMASK(v)	((v) & 0xffff)
#define	CXREG		CPU_CX
#define	SIREG		CPU_SI
#define	DIREG		CPU_DI
#define	SEGCHECK(sdp, off, len, need) \
	if (!fl->real && !fast_seg_ok((sdp), (off), (len), (need))) \
		GOTO_SLOW;
#endif

/* メモリの場所 (ptr) を得る。近道が無ければ slow へ。レジスタやメモリを変える前に使う */
#define	MEMPTR(ptr, sg, off, len, need, tags, ucrw) \
do { \
	const descriptor_t *__sdp = &CPU_STAT_SREG(sg); \
	const UINT32 __off = (off); \
	SEGCHECK(__sdp, __off, (len), (need)) \
	(ptr) = fast_ptr((tags), __sdp->u.seg.segbase + __off, (len), (ucrw)); \
	if (UNLIKELY((ptr) == NULL)) \
		GOTO_SLOW; \
} while (/*CONSTCOND*/ 0)
/* 近道が無ければ slow ではなく memrd・memwr へ (MOV 用)。mreg は、読むときはレジスタの番号、書くときは値 */
#define	MEMPTR_MOV(ptr, sg, off, len, need, tags, ucrw, reg, clk, label) \
do { \
	const descriptor_t *__sdp = &CPU_STAT_SREG(sg); \
	const UINT32 __off = (off); \
	SEGCHECK(__sdp, __off, (len), (need)) \
	(ptr) = fast_ptr((tags), __sdp->u.seg.segbase + __off, (len), (ucrw)); \
	if (UNLIKELY((ptr) == NULL)) { \
		fl->mreg = (reg); \
		fl->msize = (len); \
		fl->ea = __off; \
		fl->seg = (sg); \
		rem -= (clk); \
		GOTO_AT(label); \
	} \
} while (/*CONSTCOND*/ 0)
#define	RDPTR_MOV(ptr, sg, off, len, reg, clk) \
	MEMPTR_MOV(ptr, sg, off, len, NEED_R, TAGR, CPU_PAGE_READ_DATA, reg, clk, memrd)
#define	WRPTR_MOV(ptr, sg, off, len, val, clk) \
	MEMPTR_MOV(ptr, sg, off, len, NEED_W, TAGW, CPU_PAGE_WRITE_DATA, val, clk, memwr)
#define	MEMCALL_BEGIN() \
	CPU_PREV_EIP = EIP_OF(fl->cur); \
	CPU_EIP = EIP_OF(p); \
	FLAGS_EXPORT(); \
	CPU_REMCLOCK = rem

#define	RDPTR(ptr, sg, off, len)	MEMPTR(ptr, sg, off, len, NEED_R, TAGR, CPU_PAGE_READ_DATA)
#define	WRPTR(ptr, sg, off, len)	MEMPTR(ptr, sg, off, len, NEED_W, TAGW, CPU_PAGE_WRITE_DATA)

/* 次の命令へ */
#define	NEXT(clk) \
do { \
	rem -= (clk); \
	if (UNLIKELY(rem <= 0)) \
		GOTO_AT(out); \
	if (UNLIKELY(p >= pend)) \
		GO(edge); \
	FAST_HOOK(); \
	GOTO_TBL(optbl); \
} while (/*CONSTCOND*/ 0)

/* 命令を読む場所から EIP へ。fl->eipadj = 範囲の先頭の EIP - 範囲の先頭の場所 */
#define	EIP_OF(ptr)	((UINT32)(uintptr_t)(ptr) + fl->eipadj)
#define	INWIN(ptr)	((uintptr_t)((ptr) - fl->host) < fl->winlen)

/* 飛び先が CS の範囲の外なら slow へ (例外になる) */
#define	JMPCHECK(neweip) \
do { \
	if (UNLIKELY(((neweip) - fl->start) >= fl->winlen) && ((neweip) > CPU_STAT_CS_LIMIT)) \
		GOTO_SLOW; \
} while (/*CONSTCOND*/ 0)
/* JMPCHECK の後に飛ぶ */
#define	JMPTO(neweip, clk) \
do { \
	const UINT32 __pos = (neweip) - fl->start; \
	if (LIKELY(__pos < fl->winlen)) { \
		p = fl->host + __pos; \
		NEXT(clk); \
	} \
	fl->cur = CUR; \
	fl->eip = (neweip); \
	rem -= (clk); \
	GO(newpage); \
} while (/*CONSTCOND*/ 0)
/* 相対の分岐。たいていは今の範囲の中なので、先に場所だけで調べる */
#define	JMPREL(disp, clk) \
do { \
	const UINT32 __disp = (disp); \
	const UINT8 *__np = p + (SINT32)__disp; \
	if (LIKELY(INWIN(__np))) { \
		p = __np; \
		NEXT(clk); \
	} else { \
		const UINT32 __ne = EIPMASK(EIP_OF(p) + __disp); \
		JMPCHECK(__ne); \
		JMPTO(__ne, (clk)); \
	} \
} while (/*CONSTCOND*/ 0)

#define	IMM8S	((UINT32)(SINT32)(SINT8)*p)

/* ModR/M のアドレスを ea と seg に。p は続きのバイトの後まで進む。r/m がレジスタのときは使わない */
#if FAST_AS == 32
#define	CALCEA(m) \
do { \
	UINT32 __b = (m) & 7; \
	ea = 0; \
	if (__b == 4) { \
		const UINT32 __sib = *p++; \
		const UINT32 __idx = (__sib >> 3) & 7; \
		__b = __sib & 7; \
		if (__idx != 4) \
			ea = CPU_REGS_DWORD(__idx) << (__sib >> 6); \
	} \
	seg = SEG_D; \
	if ((m) >= 0x40) { \
		ea += CPU_REGS_DWORD(__b); \
		if ((__b & 6) == 4) \
			seg = SEG_S; \
		if ((m) >= 0x80) { \
			ea += LOADINTELDWORD(p); \
			p += 4; \
		} else { \
			ea += IMM8S; \
			p++; \
		} \
	} else if (__b == 5) { \
		ea += LOADINTELDWORD(p); \
		p += 4; \
	} else { \
		ea += CPU_REGS_DWORD(__b); \
		if (__b == 4) \
			seg = SEG_S; \
	} \
} while (/*CONSTCOND*/ 0)
#else
#define	CALCEA(m) \
do { \
	const UINT32 __rm = (m) & 7; \
	seg = SEG_D; \
	switch (__rm) { \
	case 0: ea = CPU_BX + CPU_SI; break; \
	case 1: ea = CPU_BX + CPU_DI; break; \
	case 2: ea = CPU_BP + CPU_SI; seg = SEG_S; break; \
	case 3: ea = CPU_BP + CPU_DI; seg = SEG_S; break; \
	case 4: ea = CPU_SI; break; \
	case 5: ea = CPU_DI; break; \
	case 6: ea = CPU_BP; seg = SEG_S; break; \
	default: ea = CPU_BX; break; \
	} \
	if ((m) >= 0x80) { \
		ea += LOADINTELWORD(p); \
		p += 2; \
	} else if ((m) >= 0x40) { \
		ea += IMM8S; \
		p++; \
	} else if (__rm == 6) { \
		ea = LOADINTELWORD(p); \
		p += 2; \
		seg = SEG_D; \
	} \
	ea &= 0xffff; \
} while (/*CONSTCOND*/ 0)
#endif

/* 計算。r = 結果、c = 桁上がり (fc の説明。ここではまだ、上の桁をそろえていない) */
#define	DO_ADD(r, c, d, s)	(r) = (d) + (s); (c) = ((d) & (s)) | (((d) | (s)) & ~(r))
#define	DO_OR(r, c, d, s)	(r) = (d) | (s); (c) = 0
#define	DO_ADC(r, c, d, s)	(r) = (d) + (s) + F_CF; (c) = ((d) & (s)) | (((d) | (s)) & ~(r))
#define	DO_SBB(r, c, d, s)	(r) = (d) - (s) - F_CF; (c) = (~(d) & (s)) | (~((d) ^ (s)) & (r))
#define	DO_AND(r, c, d, s)	(r) = (d) & (s); (c) = 0
#define	DO_SUB(r, c, d, s)	(r) = (d) - (s); (c) = (~(d) & (s)) | (~((d) ^ (s)) & (r))
#define	DO_XOR(r, c, d, s)	(r) = (d) ^ (s); (c) = 0
#define	DO_CMP(r, c, d, s)	DO_SUB(r, c, d, s)

#define	SETF8(r, c)	fr = (UINT32)(SINT32)(SINT8)(r); fc = ((c) << 24) | ((c) & 8)

/* グループ 1 の 8 つの計算 */
#define	DO_GRP1(n, r, c, d, s) \
	switch (n) { \
	case 0: DO_ADD(r, c, d, s); break; \
	case 1: DO_OR(r, c, d, s); break; \
	case 2: DO_ADC(r, c, d, s); break; \
	case 3: DO_SBB(r, c, d, s); break; \
	case 4: DO_AND(r, c, d, s); break; \
	case 6: DO_XOR(r, c, d, s); break; \
	default: DO_SUB(r, c, d, s); break; \
	}

/* INC・DEC は CF を変えない。of は OF になるか、af は AF になるか */
#define	SETF_INCDEC(of, af) \
	fc &= 0x80000000; \
	fc |= ((fc >> 1) ^ ((UINT32)(of) << 30)) | ((UINT32)(af) << 3)

#define	COND_CASES(X) \
	X(0, F_OF) X(1, !F_OF) X(2, F_CF) X(3, !F_CF) X(4, F_ZF) X(5, !F_ZF) \
	X(6, (F_CF || F_ZF)) X(7, !(F_CF || F_ZF)) X(8, F_SF) X(9, !F_SF) X(A, F_PF) X(B, !F_PF) \
	X(C, F_LT) X(D, !F_LT) X(E, (F_ZF || F_LT)) X(F, !(F_ZF || F_LT))

static void FL(slow)(FAST_ARGS);
static void FL(out)(FAST_ARGS);
static void FL(edge)(FAST_ARGS);
static void FL(newpage)(FAST_ARGS);
static void FL(memrd)(FAST_ARGS);
static void FL(memwr)(FAST_ARGS);
static void FL(step)(FAST_ARGS);
static void FL(step_export)(FAST_ARGS);
static void FL(step_far)(FAST_ARGS);

	/* ---- ループの出入り ---- */
/* fl->eip の命令から続ける。直接読める範囲を調べ、無ければ exec_1step へ */
static void
FL(locate)(FAST_ARGS)
{
	const UINT32 eip = fl->eip;
	UINT32 start, winlen;

	if (LIKELY(cpu_codefetch_locate(eip))) {
		start = ia32_codefetch.start;
		winlen = ia32_codefetch.len_b;
		fl->host = ia32_codefetch.host;
	} else if (!fast_rom_locate(eip, &start, &winlen, &fl->host)) {
		GO(step_far);
	}
#if FAST_AS == 16
	if (start > 0xffff)
		GO(step_export);
	if (winlen > 0x10000 - start)
		winlen = 0x10000 - start;	/* IP は 16 ビットで折り返す */
	if (eip - start >= winlen)
		GO(step_export);
#endif
	if ((SINT32)(winlen - (eip - start)) < FAST_MAXINST)
		GO(step_export);
	fl->start = start;
	fl->winlen = winlen;
	fl->eipadj = start - (UINT32)(uintptr_t)fl->host;
	p = fl->host + (eip - start);
	pend = fl->host + winlen - (FAST_MAXINST - 1);
	FAST_HOOK();
	GOTO_TBL(optbl);
}

/* CPU の状態を変数に入れて始める */
static void
FL(again)(FAST_ARGS)
{

	rem = CPU_REMCLOCK;
	FLAGS_IMPORT(bad);
	/* 近道の表の、今の特権で読むときの tag。書くときは TAGW */
	TAGR = (const UINT8 *)&ia32_tlb_fast[0][0].tag[CPU_UCRW_USER >> 3];
#if FAST_AS == 16
	fl->real = !CPU_STAT_PM;
#endif
	fl->eip = CPU_EIP;
	GO(locate);

bad:;
	GO(step);
}

/* 1 命令を exec_1step で実行して続ける。状態はもう書き戻してある */
static void
FL(step)(FAST_ARGS)
{

	FAST_HOOK();
	exec_1step();
	if (CPU_REMCLOCK <= 0)
		return;
	/* モードが変わっていたら、選び直す */
#if FAST_AS == 32
	if (LIKELY(CPU_STATSAVE.cpu_inst_default.op_32 && CPU_STATSAVE.cpu_inst_default.as_32 && CPU_STAT_SS32 && CPU_STAT_PM))
		GO(again);
#else
	if (LIKELY(!CPU_STATSAVE.cpu_inst_default.op_32 && !CPU_STATSAVE.cpu_inst_default.as_32 && !CPU_STAT_SS32))
		GO(again);
#endif
}

static void
FL(step_export)(FAST_ARGS)
{

	CPU_EIP = fl->eip;
	FLAGS_EXPORT();
	CPU_REMCLOCK = rem;
	GO(step);
}

/* 命令を直接読めない所 (ページングが有効なときの ROM など)。1 命令ごとに調べ直すと元より遅くなるので、続けて進める */
static void
FL(step_far)(FAST_ARGS)
{
	int n;

	CPU_EIP = fl->eip;
	FLAGS_EXPORT();
	CPU_REMCLOCK = rem;
	for (n = 0; n < 15; n++) {
		FAST_HOOK();
		exec_1step();
		if (CPU_REMCLOCK <= 0)
			return;
	}
	GO(step);
}

/* 今の命令 (fl->cur から) を exec_1step に任せる */
static void
FL(slow)(FAST_ARGS)
{

	FAST_UNHOOK();
	fl->eip = EIP_OF(fl->cur);
	GO(step_export);
}

/* 次の命令 (p) がページの終わりに近い */
static void
FL(edge)(FAST_ARGS)
{

	fl->eip = EIP_OF(p);
	GO(step_export);
}

/* 今の範囲の外 (fl->eip) へ飛んだ。クロックは引いてある。fl->cur は飛んだ命令 */
static void
FL(newpage)(FAST_ARGS)
{

	if (rem <= 0) {
		CPU_PREV_EIP = EIP_OF(fl->cur);
		CPU_EIP = fl->eip;
		FLAGS_EXPORT();
		CPU_REMCLOCK = rem;
		return;
	}
	GO(locate);
}

/* クロックを使い切った */
static void
FL(out)(FAST_ARGS)
{

	CPU_PREV_EIP = EIP_OF(fl->cur);
	CPU_EIP = EIP_OF(p);
	FLAGS_EXPORT();
	CPU_REMCLOCK = rem;
}

/*
 * 近道が無い所 (VRAM・ウィンドウアクセラレータ・TLB に無いページなど) の MOV。元と同じ関数で読み書きする。
 * 例外なら EIP は CPU_PREV_EIP に戻る。fl->mreg = 読むときはレジスタの番号、書くときは値、fl->msize = 大きさ
 */
static void
FL(memrd)(FAST_ARGS)
{
	const UINT32 n = fl->mreg;

	MEMCALL_BEGIN();
	switch (fl->msize) {
	case 1:
		FR8(n) = cpu_vmemoryread_b(fl->seg, fl->ea);
		break;
	case 2:
		CPU_REGS_WORD(n) = cpu_vmemoryread_w(fl->seg, fl->ea);
		break;
	default:
		CPU_REGS_DWORD(n) = cpu_vmemoryread_d(fl->seg, fl->ea);
		break;
	}
	if (CPU_REMCLOCK > 0)
		GO(again);
}

static void
FL(memwr)(FAST_ARGS)
{

	MEMCALL_BEGIN();
	switch (fl->msize) {
	case 1:
		cpu_vmemorywrite_b(fl->seg, fl->ea, (UINT8)fl->mreg);
		break;
	case 2:
		cpu_vmemorywrite_w(fl->seg, fl->ea, (UINT16)fl->mreg);
		break;
	default:
		cpu_vmemorywrite_d(fl->seg, fl->ea, fl->mreg);
		break;
	}
	if (CPU_REMCLOCK > 0)
		GO(again);
}

	/* ---- 前置き ---- */
#define	V(n)		FL(n##_n)
#define	OPBEG(n)	OPBEG_(FL(n), 0)
#define	OPBEG2(n)	OPBEG_(FL(n), 1)
#define	CUR		(p0 - 1)
#define	PFX_SEG(n, idx) \
OPBEG(n) \
	fl->cur = CUR; \
	fl->ovr = (idx); \
	GOTO_TBL(optbl_s); \
OPEND
PFX_SEG(pfx_es, CPU_ES_INDEX)
PFX_SEG(pfx_cs, CPU_CS_INDEX)
PFX_SEG(pfx_ss, CPU_SS_INDEX)
PFX_SEG(pfx_ds, CPU_DS_INDEX)
PFX_SEG(pfx_fs, CPU_FS_INDEX)
PFX_SEG(pfx_gs, CPU_GS_INDEX)
#undef	PFX_SEG
OPBEG(pfx_os)
	fl->cur = CUR;
	GOTO_TBL(optbl_o);
OPEND

	/* ---- 前置きなしのときだけ使う命令 ---- */
#define	JCC(n, c) \
OPBEG(jb##n) \
	if (c) { \
		const UINT32 __d = IMM8S; \
		p++; \
		JMPREL(__d, 7); \
	} \
	p++; \
	NEXT(2); \
OPEND
	COND_CASES(JCC)
#undef	JCC

#if FAST_AS == 32
#define	IMMV()		LOADINTELDWORD(p)
#define	IMMVLEN		4
#define	RETSIZE		4
#define	RDRET(ptr)	LOADINTELDWORD(ptr)
#define	WRRET(ptr, v)	STOREINTELDWORD(ptr, (v))
#else
#define	IMMV()		((UINT32)LOADINTELWORD(p))
#define	IMMVLEN		2
#define	RETSIZE		2
#define	RDRET(ptr)	((UINT32)LOADINTELWORD(ptr))
#define	WRRET(ptr, v)	STOREINTELWORD(ptr, (UINT16)(v))
#endif
#define	JCCV(n, c) \
OPBEG2(jv##n) \
	if (c) { \
		const UINT32 __d = IMMV(); \
		p += IMMVLEN; \
		JMPREL(__d, 7); \
	} \
	p += IMMVLEN; \
	NEXT(2); \
OPEND
	COND_CASES(JCCV)
#undef	JCCV

OPBEG(jmpb)
	{
		const UINT32 d = IMM8S;
		p++;
		JMPREL(d, 7);
	}
OPEND
OPBEG(jmpv)
	{
		const UINT32 d = IMMV();
		p += IMMVLEN;
		JMPREL(d, 7);
	}
OPEND
OPBEG(jcxz)
	{
		const UINT32 d = IMM8S;
		p++;
		if (CXREG == 0)
			JMPREL(d, 8);
		NEXT(4);
	}
OPEND
OPBEG(loop)
	{
		const UINT32 d = IMM8S;
		UINT32 ne;
		p++;
		if (CXREG != 1) {
			ne = EIPMASK(EIP_OF(p) + d);
			JMPCHECK(ne);
			CXREG--;
			JMPTO(ne, 8);
		}
		CXREG--;
		NEXT(4);
	}
OPEND
OPBEG(call)
	{
		UINT32 ret, ne;
		UINT8 *ptr;
		ne = IMMV();
		p += IMMVLEN;
		ret = EIP_OF(p);
		ne = EIPMASK(ret + ne);
		JMPCHECK(ne);
		ea = EIPMASK(SPREG - RETSIZE);
		WRPTR(ptr, CPU_SS_INDEX, ea, RETSIZE);
		WRRET(ptr, ret);
		SPREG = ea;
		JMPTO(ne, 7);
	}
OPEND
OPBEG(ret)
	{
		UINT32 ne;
		const UINT8 *ptr;
		RDPTR(ptr, CPU_SS_INDEX, SPREG, RETSIZE);
		ne = RDRET(ptr);
		JMPCHECK(ne);
		SPREG += RETSIZE;
		JMPTO(ne, 11);
	}
OPEND
OPBEG(retiw)
	{
		UINT32 ne;
		const UINT8 *ptr;
		RDPTR(ptr, CPU_SS_INDEX, SPREG, RETSIZE);
		ne = RDRET(ptr);
		JMPCHECK(ne);
		SPREG += RETSIZE + LOADINTELWORD(p);
		JMPTO(ne, 11);
	}
OPEND
OPBEG(leave)
	{
		const UINT8 *ptr;
#if FAST_AS == 32
		ea = CPU_EBP;
		RDPTR(ptr, CPU_SS_INDEX, ea, 4);
		CPU_ESP = ea + 4;
		CPU_EBP = LOADINTELDWORD(ptr);
#else
		ea = CPU_BP;
		RDPTR(ptr, CPU_SS_INDEX, ea, 2);
		CPU_SP = (UINT16)(ea + 2);
		CPU_BP = LOADINTELWORD(ptr);
#endif
		NEXT(4);
	}
OPEND
OPBEG(nop)	/* リアル モード・V86 では、BIOS の呼び出しのことがある */
	if (UNLIKELY(!CPU_STAT_PM || CPU_STAT_VM86))
		GOTO_SLOW;
	NEXT(0);
OPEND
OPBEG(cmc)	/* CF だけを変え、OF は変えない */
	fc ^= 0xc0000000;
	NEXT(2);
OPEND
OPBEG(clc)
	if (F_CF)
		fc ^= 0xc0000000;
	NEXT(2);
OPEND
OPBEG(stc)
	if (!F_CF)
		fc ^= 0xc0000000;
	NEXT(2);
OPEND
OPBEG(cld)
	CPU_FLAGH &= ~(D_FLAG >> 8);
	NEXT(2);
OPEND
OPBEG(std)
	CPU_FLAGH |= (D_FLAG >> 8);
	NEXT(2);
OPEND

	/* ---- 繰り返しの前置き ---- */
OPBEG(repe)
	/* REP MOVS・STOS (前から後ろ)。1 回ごとのクロックと、クロックが尽きたら途中で抜けて続きから始めるのは元と同じ */
	{
		UINT32 cx, n, size, clk, si, di, done, relocate;
		const UINT8 *sp;
		UINT8 *dp;

		op = *p;
		size = 1;
		if (op == 0x66) {
			size = (FAST_AS == 32) ? 2 : 4;
			op = p[1];
			if (op != 0xa5 && op != 0xab)
				GOTO_SLOW;
			p++;
		} else if (op == 0xa5 || op == 0xab) {
			size = (FAST_AS == 32) ? 4 : 2;
		} else if (op != 0xa4 && op != 0xaa) {
			GOTO_SLOW;
		}
		p++;
		if (CPU_FLAGH & (D_FLAG >> 8))
			GOTO_SLOW;
		cx = CXREG;
		clk = (op >= 0xaa) ? 3 : 5;
		if (cx == 0)
			NEXT(5);
		done = 0;
		relocate = 0;
		do {
			const descriptor_t *sdp;

			/* ページの終わりまで、残りの回数、残りのクロックのうち、いちばん少ない回数をまとめる */
			di = DIREG;
			sdp = &CPU_STAT_SREG(CPU_ES_INDEX);
			n = (CPU_PAGE_SIZE - ((sdp->u.seg.segbase + di) & CPU_PAGE_MASK)) / size;
			if (n > cx)
				n = cx;
#if FAST_AS == 16
			if (n > (0x10000 - di) / size)
				n = (0x10000 - di) / size;
#endif
			si = 0;
			if (op < 0xaa) {
				UINT32 m;
				si = SIREG;
				m = (CPU_PAGE_SIZE - ((CPU_STAT_SREG(CPU_DS_INDEX).u.seg.segbase + si) & CPU_PAGE_MASK)) / size;
				if (n > m)
					n = m;
#if FAST_AS == 16
				if (n > (0x10000 - si) / size)
					n = (0x10000 - si) / size;
#endif
			}
			{
				/* 先頭の回は 5 クロックも引くので、その後の残りで数える */
				const SINT32 r = rem - (done ? 0 : 5);
				const UINT32 m = (r > 0) ? ((UINT32)r + clk - 1) / clk : 1;
				if (n > m)
					n = m;
			}
			if (n == 0)
				goto rep_one;
			dp = NULL;
			sp = NULL;
#if FAST_AS == 16
			if (fl->real || fast_seg_ok(sdp, di, n * size, NEED_W))
#else
			if (fast_seg_ok(sdp, di, n * size, NEED_W))
#endif
				dp = fast_ptr(TAGW, sdp->u.seg.segbase + di, n * size, CPU_PAGE_WRITE_DATA);
			if (dp == NULL)
				goto rep_one;
			if (op < 0xaa) {
				sdp = &CPU_STAT_SREG(CPU_DS_INDEX);
#if FAST_AS == 16
				if (fl->real || fast_seg_ok(sdp, si, n * size, NEED_R))
#else
				if (fast_seg_ok(sdp, si, n * size, NEED_R))
#endif
					sp = fast_ptr(TAGR, sdp->u.seg.segbase + si, n * size, CPU_PAGE_READ_DATA);
				if (sp == NULL)
					goto rep_one;
				fast_movs(dp, sp, n, size);
				SIREG += n * size;
			} else {
				fast_stos(dp, CPU_EAX, n, size);
			}
			DIREG += n * size;
			CXREG -= n;
			cx -= n;
			if (!done) {
				done = 1;
				rem -= 5;
			}
			rem -= n * clk;
			if (0) {
		rep_one:
				/* 近道が無い所や、ページをまたぐ 1 回は、元の関数で行う (例外なら、ここまでの分は終わっている) */
				if (!done) {
					done = 1;
					rem -= 5;
				}
				CPU_PREV_EIP = EIP_OF(CUR);
				CPU_EIP = EIP_OF(p);
				FLAGS_EXPORT();
				CPU_REMCLOCK = rem;
				fast_rep_one(op, size == ((FAST_AS == 32) ? 2 : 4));
				rem = CPU_REMCLOCK;
				CXREG--;
				cx--;
				relocate = 1;
			}
			if (cx == 0) {
				if (!relocate)
					NEXT(0);
				/* 命令を読む範囲を、念のため調べ直す */
				fl->eip = EIP_OF(p);
				GOTO_AT(newpage);
			}
		} while (rem > 0);
		/* 途中で時間切れ: 次も同じ命令から */
		p = CUR;
		GOTO_AT(out);
	}
OPEND
#undef	V
#undef	OPBEG
#undef	OPBEG2
#undef	CUR

	/* ---- 前置きなし ---- */
#define	V(n)		FL(n##_n)
#define	OPBEG(n)	OPBEG_(V(n), 0)
#define	OPBEG2(n)	OPBEG_(V(n), 1)
#define	CUR		(p0 - 1)
#define	OS		FAST_AS
#define	SEG_D		CPU_DS_INDEX
#define	SEG_S		CPU_SS_INDEX
#define	OP2TBL		op2tbl
#include "fastops.mcr"
#undef	V
#undef	OPBEG
#undef	OPBEG2
#undef	CUR
#undef	OS
#undef	SEG_D
#undef	SEG_S
#undef	OP2TBL
	/* ---- 66h ---- */
#define	V(n)		FL(n##_o)
#define	OPBEG(n)	OPBEG_(V(n), 0)
#define	OPBEG2(n)	OPBEG_(V(n), 1)
#define	CUR		fl->cur
#if FAST_AS == 32
#define	OS		16
#else
#define	OS		32
#endif
#define	OS_PREFIX
#define	SEG_D		CPU_DS_INDEX
#define	SEG_S		CPU_SS_INDEX
#define	OP2TBL		op2tbl_o
#include "fastops.mcr"
#undef	V
#undef	OPBEG
#undef	OPBEG2
#undef	CUR
#undef	OS
#undef	OS_PREFIX
#undef	SEG_D
#undef	SEG_S
#undef	OP2TBL
	/* ---- セグメントの前置き ---- */
#define	V(n)		FL(n##_s)
#define	OPBEG(n)	OPBEG_(V(n), 0)
#define	OPBEG2(n)	OPBEG_(V(n), 1)
#define	CUR		fl->cur
#define	OS		FAST_AS
#define	SEG_D		fl->ovr
#define	SEG_S		fl->ovr
#define	OP2TBL		op2tbl_s
#include "fastops.mcr"
#undef	V
#undef	OPBEG
#undef	OPBEG2
#undef	CUR
#undef	OS
#undef	SEG_D
#undef	SEG_S
#undef	OP2TBL

/* 命令の表の 1 行 (16 個) */
#define	ROW8(h, l0, l1, l2, l3, l4, l5, l6, l7) \
	[h+0] = FL(l0), [h+1] = FL(l1), [h+2] = FL(l2), [h+3] = FL(l3), [h+4] = FL(l4), [h+5] = FL(l5), [h+6] = FL(l6), [h+7] = FL(l7)
#define	OPTABLE(V) \
	[0 ... 255] = FL(undef##V), \
	ALUROW(0x00, ADD, V), ALUROW(0x08, OR, V), ALUROW(0x10, ADC, V), ALUROW(0x18, SBB, V), \
	ALUROW(0x20, AND, V), ALUROW(0x28, SUB, V), ALUROW(0x30, XOR, V), ALUROW(0x38, CMP, V), \
	ROW8(0x40, inc##V, inc##V, inc##V, inc##V, inc##V, inc##V, inc##V, inc##V), \
	ROW8(0x48, dec##V, dec##V, dec##V, dec##V, dec##V, dec##V, dec##V, dec##V), \
	ROW8(0x50, push##V, push##V, push##V, push##V, push##V, push##V, push##V, push##V), \
	ROW8(0x58, pop##V, pop##V, pop##V, pop##V, pop##V, pop##V, pop##V, pop##V), \
	[0x68] = FL(pushiv##V), [0x69] = FL(imuliv##V), [0x6a] = FL(pushib##V), [0x6b] = FL(imulib##V), \
	[0x80] = FL(g1eb##V), [0x81] = FL(g1eviv##V), [0x82] = FL(g1eb##V), [0x83] = FL(g1evib##V), \
	[0x84] = FL(testeb##V), [0x85] = FL(testev##V), [0x86] = FL(xchgeb##V), [0x87] = FL(xchgev##V), \
	[0x88] = FL(movebgb##V), [0x89] = FL(movevgv##V), [0x8a] = FL(movgbeb##V), [0x8b] = FL(movgvev##V), \
	[0x8d] = FL(lea##V), \
	[0x91] = FL(xchga##V), [0x92] = FL(xchga##V), [0x93] = FL(xchga##V), [0x94] = FL(xchga##V), \
	[0x95] = FL(xchga##V), [0x96] = FL(xchga##V), [0x97] = FL(xchga##V), \
	[0x98] = FL(cbw##V), [0x99] = FL(cwd##V), [0x9c] = FL(pushf##V), \
	[0xa0] = FL(movalob##V), [0xa1] = FL(movaov##V), [0xa2] = FL(movobal##V), [0xa3] = FL(movova##V), \
	[0xa4] = FL(movsb##V), [0xa5] = FL(movsv##V), [0xa8] = FL(testalib##V), [0xa9] = FL(testaiv##V), \
	[0xaa] = FL(stosb##V), [0xab] = FL(stosv##V), [0xac] = FL(lodsb##V), [0xad] = FL(lodsv##V), \
	ROW8(0xb0, movib##V, movib##V, movib##V, movib##V, movib##V, movib##V, movib##V, movib##V), \
	ROW8(0xb8, moviv##V, moviv##V, moviv##V, moviv##V, moviv##V, moviv##V, moviv##V, moviv##V), \
	[0xc0] = FL(g2ebib##V), [0xc1] = FL(g2evib##V), [0xc6] = FL(movebib##V), [0xc7] = FL(moveviv##V), \
	[0xd0] = FL(g2eb1##V), [0xd1] = FL(g2ev1##V), [0xd2] = FL(g2ebcl##V), [0xd3] = FL(g2evcl##V), \
	[0xf6] = FL(g3eb##V), [0xf7] = FL(g3ev##V), [0xfe] = FL(g4##V), [0xff] = FL(g5##V), \
	[0x0f] = FL(esc0f##V)
#define	ALUROW(h, n, V) \
	[h+0] = FL(n##ebgb##V), [h+1] = FL(n##evgv##V), [h+2] = FL(n##gbeb##V), [h+3] = FL(n##gvev##V), \
	[h+4] = FL(n##alib##V), [h+5] = FL(n##aiv##V)

#define	OPTABLE2(V) \
	[0 ... 255] = FL(undef2##V), \
	ROW8(0x90, set0##V, set1##V, set2##V, set3##V, set4##V, set5##V, set6##V, set7##V), \
	ROW8(0x98, set8##V, set9##V, setA##V, setB##V, setC##V, setD##V, setE##V, setF##V), \
	[0xa3] = FL(btevgv##V), [0xa4] = FL(shldib##V), [0xa5] = FL(shldcl##V), [0xac] = FL(shrdib##V), [0xad] = FL(shrdcl##V), \
	[0xaf] = FL(imulgvev##V), [0xba] = FL(g8##V), \
	[0xb6] = FL(movzxb##V), [0xb7] = FL(movzxw##V), [0xbe] = FL(movsxb##V), [0xbf] = FL(movsxw##V)


static struct fast_ctx CTX = {
	.optbl = {
		OPTABLE(_n),
		ROW8(0x70, jb0, jb1, jb2, jb3, jb4, jb5, jb6, jb7),
		ROW8(0x78, jb8, jb9, jbA, jbB, jbC, jbD, jbE, jbF),
		[0x26] = FL(pfx_es), [0x2e] = FL(pfx_cs), [0x36] = FL(pfx_ss), [0x3e] = FL(pfx_ds),
		[0x64] = FL(pfx_fs), [0x65] = FL(pfx_gs), [0x66] = FL(pfx_os),
		[0x90] = FL(nop), [0xc2] = FL(retiw), [0xc3] = FL(ret), [0xc9] = FL(leave),
		[0xe2] = FL(loop), [0xe3] = FL(jcxz), [0xe8] = FL(call), [0xe9] = FL(jmpv), [0xeb] = FL(jmpb),
		[0xf3] = FL(repe), [0xf5] = FL(cmc), [0xf8] = FL(clc), [0xf9] = FL(stc),
		[0xfc] = FL(cld), [0xfd] = FL(std),
	},
	.optbl_o = { OPTABLE(_o) },
	.optbl_s = { OPTABLE(_s) },
	.op2tbl = {
		OPTABLE2(_n),
		ROW8(0x80, jv0, jv1, jv2, jv3, jv4, jv5, jv6, jv7),
		ROW8(0x88, jv8, jv9, jvA, jvB, jvC, jvD, jvE, jvF),
	},
	.op2tbl_o = { OPTABLE2(_o) },
	.op2tbl_s = { OPTABLE2(_s) },
};

/* CPU の状態から変数を用意して始める。CPU_REMCLOCK が 0 以下になるか、モードが変わったら戻る */
static void
FAST_NAME(void)
{

	FL(again)(NULL, 0, 0, 0, NULL, &CTX FAST_START);
}

#undef	SPREG
#undef	EIPMASK
#undef	CXREG
#undef	SIREG
#undef	DIREG
#undef	SEGCHECK
#undef	MEMPTR
#undef	RDPTR
#undef	WRPTR
#undef	MEMPTR_MOV
#undef	RDPTR_MOV
#undef	WRPTR_MOV
#undef	MEMCALL_BEGIN
#undef	NEXT
#undef	EIP_OF
#undef	JMPCHECK
#undef	JMPTO
#undef	JMPREL
#undef	CALCEA
#undef	IMM8S
#undef	IMMV
#undef	IMMVLEN
#undef	RETSIZE
#undef	RDRET
#undef	WRRET
#undef	DO_ADD
#undef	DO_OR
#undef	DO_ADC
#undef	DO_SBB
#undef	DO_AND
#undef	DO_SUB
#undef	DO_XOR
#undef	DO_CMP
#undef	DO_GRP1
#undef	SETF8
#undef	SETF_INCDEC
#undef	COND_CASES
#undef	ROW8
#undef	OPTABLE
#undef	ALUROW
#undef	OPTABLE2
#undef	FAST_CAT_
#undef	FAST_CAT
#undef	FL
#undef	CTX
#undef	OPBEG_
#undef	OPEND
#undef	GO
#undef	GOTO_AT
#undef	GOTO_SLOW
#undef	GOTO_TBL
#undef	INWIN
