/*
 * ANDROID-FAST: ループの本体。fastloop.c から、FAST_AS (アドレスとスタックの大きさ、いつものオペランドの大きさ) を
 * 32 と 16 にして 2 回読み込む。命令は fastops.mcr にあり、表は 3 つ:
 *   0x000: 前置きなし、0x100: 前置き 66h (もう一方の大きさ)、0x200: セグメントの前置きつき。
 * 0F の後の 2 バイト目は、それぞれの表 (op2) を引く
 */

#define	FAST_CAT_(a,b)	a##b
#define	FAST_CAT(a,b)	FAST_CAT_(a,b)

#if FAST_AS == 32
#define	SPREG		CPU_ESP
#define	EIPMASK(v)	(v)
#define	CXREG		CPU_ECX
#define	SIREG		CPU_ESI
#define	DIREG		CPU_EDI
#define	SEGCHECK(sdp, off, len, need) \
	if (UNLIKELY(((sdp)->flag & ((need) | CPU_DESC_FLAG_WHOLEADR)) != ((need) | CPU_DESC_FLAG_WHOLEADR))) { \
		if (!fast_seg_ok((sdp), (off), (len), (need))) \
			goto slow; \
	}
#else
#define	SPREG		CPU_SP
#define	EIPMASK(v)	((v) & 0xffff)
#define	CXREG		CPU_CX
#define	SIREG		CPU_SI
#define	DIREG		CPU_DI
#define	SEGCHECK(sdp, off, len, need) \
	if (!real && !fast_seg_ok((sdp), (off), (len), (need))) \
		goto slow;
#endif

/* メモリの場所 (ptr) を得る。近道が無ければ slow へ。レジスタやメモリを変える前に使う */
#define	MEMPTR(ptr, sg, off, len, need, tags, ucrw) \
do { \
	const descriptor_t *__sdp = &CPU_STAT_SREG(sg); \
	const UINT32 __off = (off); \
	SEGCHECK(__sdp, __off, (len), (need)) \
	(ptr) = fast_ptr((tags), __sdp->u.seg.segbase + __off, (len), (ucrw)); \
	if (UNLIKELY((ptr) == NULL)) \
		goto slow; \
} while (/*CONSTCOND*/ 0)
/* 近道が無ければ slow ではなく memrd・memwr へ (MOV 用)。mreg は、読むときはレジスタの番号、書くときは値 */
#define	MEMPTR_MOV(ptr, sg, off, len, need, tags, ucrw, reg, clk, label) \
do { \
	const descriptor_t *__sdp = &CPU_STAT_SREG(sg); \
	const UINT32 __off = (off); \
	SEGCHECK(__sdp, __off, (len), (need)) \
	(ptr) = fast_ptr((tags), __sdp->u.seg.segbase + __off, (len), (ucrw)); \
	if (UNLIKELY((ptr) == NULL)) { \
		mreg = (reg); \
		msize = (len); \
		mclk = (clk); \
		goto label; \
	} \
} while (/*CONSTCOND*/ 0)
#define	RDPTR_MOV(ptr, sg, off, len, reg, clk) \
	MEMPTR_MOV(ptr, sg, off, len, NEED_R, tagr, CPU_PAGE_READ_DATA, reg, clk, memrd)
#define	WRPTR_MOV(ptr, sg, off, len, val, clk) \
	MEMPTR_MOV(ptr, sg, off, len, NEED_W, tagw, CPU_PAGE_WRITE_DATA, val, clk, memwr)
#define	MEMCALL_BEGIN() \
	CPU_PREV_EIP = EIP_OF(cur); \
	CPU_EIP = EIP_OF(p); \
	FLAGS_EXPORT(); \
	CPU_REMCLOCK = rem - mclk

#define	RDPTR(ptr, sg, off, len)	MEMPTR(ptr, sg, off, len, NEED_R, tagr, CPU_PAGE_READ_DATA)
#define	WRPTR(ptr, sg, off, len)	MEMPTR(ptr, sg, off, len, NEED_W, tagw, CPU_PAGE_WRITE_DATA)

/* 次の命令へ */
#define	NEXT(clk) \
do { \
	rem -= (clk); \
	if (UNLIKELY(rem <= 0)) \
		goto out; \
	cur = p; \
	if (UNLIKELY(p >= pend)) \
		goto edge; \
	FAST_HOOK(); \
	op = *p++; \
	goto *optbl[op]; \
} while (/*CONSTCOND*/ 0)

#define	EIP_OF(ptr)	((UINT32)((ptr) - host) + start)

/* 飛び先が CS の範囲の外なら slow へ (例外になる) */
#define	JMPCHECK(neweip) \
do { \
	if (UNLIKELY(((neweip) - start) >= winlen) && ((neweip) > CPU_STAT_CS_LIMIT)) \
		goto slow; \
} while (/*CONSTCOND*/ 0)
/* JMPCHECK の後に飛ぶ */
#define	JMPTO(neweip, clk) \
do { \
	const UINT32 __pos = (neweip) - start; \
	if (LIKELY(__pos < winlen)) { \
		p = host + __pos; \
		NEXT(clk); \
	} \
	eip = (neweip); \
	rem -= (clk); \
	goto newpage; \
} while (/*CONSTCOND*/ 0)
#define	JMPREL(disp, clk) \
do { \
	const UINT32 __ne = EIPMASK(EIP_OF(p) + (disp)); \
	JMPCHECK(__ne); \
	JMPTO(__ne, (clk)); \
} while (/*CONSTCOND*/ 0)

#define	IMM8S	((UINT32)(SINT32)(SINT8)*p)

/* ModR/M のアドレスを ea と seg に。p は続きのバイトの後まで進む。r/m がレジスタのときは使わない */
#if FAST_AS == 32
#define	CALCEA(m) \
do { \
	const UINT32 __rm = (m) & 7; \
	if (UNLIKELY(__rm == 4)) { \
		const UINT32 __sib = *p++; \
		const UINT32 __base = __sib & 7; \
		const UINT32 __idx = (__sib >> 3) & 7; \
		seg = SEG_D; \
		if ((m) >= 0x80) { \
			ea = CPU_REGS_DWORD(__base) + LOADINTELDWORD(p); \
			p += 4; \
			if ((__base & 6) == 4) \
				seg = SEG_S; \
		} else if ((m) >= 0x40) { \
			ea = CPU_REGS_DWORD(__base) + IMM8S; \
			p++; \
			if ((__base & 6) == 4) \
				seg = SEG_S; \
		} else if (__base == 5) { \
			ea = LOADINTELDWORD(p); \
			p += 4; \
		} else { \
			ea = CPU_REGS_DWORD(__base); \
			if (__base == 4) \
				seg = SEG_S; \
		} \
		if (__idx != 4) \
			ea += CPU_REGS_DWORD(__idx) << (__sib >> 6); \
	} else { \
		seg = SEG_D; \
		if ((m) >= 0x80) { \
			ea = CPU_REGS_DWORD(__rm) + LOADINTELDWORD(p); \
			p += 4; \
			if (__rm == 5) \
				seg = SEG_S; \
		} else if ((m) >= 0x40) { \
			ea = CPU_REGS_DWORD(__rm) + IMM8S; \
			p++; \
			if (__rm == 5) \
				seg = SEG_S; \
		} else if (__rm == 5) { \
			ea = LOADINTELDWORD(p); \
			p += 4; \
		} else { \
			ea = CPU_REGS_DWORD(__rm); \
		} \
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

/* 同じ計算を、関数で行う (あまり使わない命令で、コードを短くするため)。戻り値は、下位 32 ビットが ea、次が SS かどうか、その次が長さ */
#define	CALCEA_CALL(m) \
do { \
	const UINT64 __e = FAST_EA(p, (m)); \
	ea = (UINT32)__e; \
	seg = (__e & ((UINT64)1 << 32)) ? SEG_S : SEG_D; \
	p += (UINT32)(__e >> 40); \
} while (/*CONSTCOND*/ 0)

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

/* 命令の表の 1 行 (16 個) */
#define	ROW8(h, l0, l1, l2, l3, l4, l5, l6, l7) \
	[h+0] = &&l0, [h+1] = &&l1, [h+2] = &&l2, [h+3] = &&l3, [h+4] = &&l4, [h+5] = &&l5, [h+6] = &&l6, [h+7] = &&l7
#define	OPTABLE(V) \
	[0 ... 255] = &&slow, \
	ALUROW(0x00, ADD, V), ALUROW(0x08, OR, V), ALUROW(0x10, ADC, V), ALUROW(0x18, SBB, V), \
	ALUROW(0x20, AND, V), ALUROW(0x28, SUB, V), ALUROW(0x30, XOR, V), ALUROW(0x38, CMP, V), \
	ROW8(0x40, inc##V, inc##V, inc##V, inc##V, inc##V, inc##V, inc##V, inc##V), \
	ROW8(0x48, dec##V, dec##V, dec##V, dec##V, dec##V, dec##V, dec##V, dec##V), \
	ROW8(0x50, push##V, push##V, push##V, push##V, push##V, push##V, push##V, push##V), \
	ROW8(0x58, pop##V, pop##V, pop##V, pop##V, pop##V, pop##V, pop##V, pop##V), \
	[0x68] = &&pushiv##V, [0x69] = &&imuliv##V, [0x6a] = &&pushib##V, [0x6b] = &&imulib##V, \
	[0x80] = &&g1eb##V, [0x81] = &&g1eviv##V, [0x82] = &&g1eb##V, [0x83] = &&g1evib##V, \
	[0x84] = &&testeb##V, [0x85] = &&testev##V, [0x86] = &&xchgeb##V, [0x87] = &&xchgev##V, \
	[0x88] = &&movebgb##V, [0x89] = &&movevgv##V, [0x8a] = &&movgbeb##V, [0x8b] = &&movgvev##V, \
	[0x8d] = &&lea##V, \
	[0x91] = &&xchga##V, [0x92] = &&xchga##V, [0x93] = &&xchga##V, [0x94] = &&xchga##V, \
	[0x95] = &&xchga##V, [0x96] = &&xchga##V, [0x97] = &&xchga##V, \
	[0x98] = &&cbw##V, [0x99] = &&cwd##V, [0x9c] = &&pushf##V, \
	[0xa0] = &&movalob##V, [0xa1] = &&movaov##V, [0xa2] = &&movobal##V, [0xa3] = &&movova##V, \
	[0xa4] = &&movsb##V, [0xa5] = &&movsv##V, [0xa8] = &&testalib##V, [0xa9] = &&testaiv##V, \
	[0xaa] = &&stosb##V, [0xab] = &&stosv##V, [0xac] = &&lodsb##V, [0xad] = &&lodsv##V, \
	ROW8(0xb0, movib##V, movib##V, movib##V, movib##V, movib##V, movib##V, movib##V, movib##V), \
	ROW8(0xb8, moviv##V, moviv##V, moviv##V, moviv##V, moviv##V, moviv##V, moviv##V, moviv##V), \
	[0xc0] = &&g2ebib##V, [0xc1] = &&g2evib##V, [0xc6] = &&movebib##V, [0xc7] = &&moveviv##V, \
	[0xd0] = &&g2eb1##V, [0xd1] = &&g2ev1##V, [0xd2] = &&g2ebcl##V, [0xd3] = &&g2evcl##V, \
	[0xf6] = &&g3eb##V, [0xf7] = &&g3ev##V, [0xfe] = &&g4##V, [0xff] = &&g5##V, \
	[0x0f] = &&esc0f##V
#define	ALUROW(h, n, V) \
	[h+0] = &&n##ebgb##V, [h+1] = &&n##evgv##V, [h+2] = &&n##gbeb##V, [h+3] = &&n##gvev##V, \
	[h+4] = &&n##alib##V, [h+5] = &&n##aiv##V

#define	OPTABLE2(V) \
	[0 ... 255] = &&slow, \
	ROW8(0x90, set0##V, set1##V, set2##V, set3##V, set4##V, set5##V, set6##V, set7##V), \
	ROW8(0x98, set8##V, set9##V, setA##V, setB##V, setC##V, setD##V, setE##V, setF##V), \
	[0xa3] = &&btevgv##V, [0xa4] = &&shldib##V, [0xa5] = &&shldcl##V, [0xac] = &&shrdib##V, [0xad] = &&shrdcl##V, \
	[0xaf] = &&imulgvev##V, [0xba] = &&g8##V, \
	[0xb6] = &&movzxb##V, [0xb7] = &&movzxw##V, [0xbe] = &&movsxb##V, [0xbf] = &&movsxw##V

#define	SEG_D	0
#define	SEG_S	1
static UINT64 __attribute__((noinline))
FAST_EA(const UINT8 *p, UINT32 m)
{
	const UINT8 * const p0 = p;
	UINT32 ea, seg;

	CALCEA(m);
	return (UINT64)ea | ((UINT64)seg << 32) | ((UINT64)(p - p0) << 40);
}
#undef	SEG_D
#undef	SEG_S

static void
FAST_NAME(void)
{
	static const void * const optbl[256] = {
		OPTABLE(_n),
		ROW8(0x70, jb0, jb1, jb2, jb3, jb4, jb5, jb6, jb7),
		ROW8(0x78, jb8, jb9, jbA, jbB, jbC, jbD, jbE, jbF),
		[0x26] = &&pfx_es, [0x2e] = &&pfx_cs, [0x36] = &&pfx_ss, [0x3e] = &&pfx_ds,
		[0x64] = &&pfx_fs, [0x65] = &&pfx_gs, [0x66] = &&pfx_os,
		[0x90] = &&nop, [0xc2] = &&retiw, [0xc3] = &&ret, [0xc9] = &&leave,
		[0xe2] = &&loop, [0xe3] = &&jcxz, [0xe8] = &&call, [0xe9] = &&jmpv, [0xeb] = &&jmpb,
		[0xf2] = &&repne, [0xf3] = &&repe, [0xf5] = &&cmc, [0xf8] = &&clc, [0xf9] = &&stc,
		[0xfc] = &&cld, [0xfd] = &&std,
	};
	static const void * const optbl_o[256] = { OPTABLE(_o), };
	static const void * const optbl_s[256] = { OPTABLE(_s), };
	static const void * const op2tbl[256] = {
		OPTABLE2(_n),
		ROW8(0x80, jv0, jv1, jv2, jv3, jv4, jv5, jv6, jv7),
		ROW8(0x88, jv8, jv9, jvA, jvB, jvC, jvD, jvE, jvF),
	};
	static const void * const op2tbl_o[256] = { OPTABLE2(_o), };
	static const void * const op2tbl_s[256] = { OPTABLE2(_s), };

	const UINT8 *p, *pend, *cur, *host;	/* 次に読む所、これ以上なら edge、今の命令の先頭、start の場所 */
	const UINT8 *tagr, *tagw;		/* 近道の表の、今の特権で読む・書くときの tag */
	UINT32 start, winlen;
	UINT32 fr, fc;
	UINT32 op, ea, eip;
	UINT32 seg, ovr;
	UINT32 mreg, msize;
	SINT32 mclk;
	SINT32 rem;
#if FAST_AS == 16
	BOOL real;
#endif

	ovr = 0;
again:
	eip = CPU_EIP;
	FLAGS_IMPORT(step);
	rem = CPU_REMCLOCK;
	{
		const UINT um = CPU_UCRW_USER >> 3;
		tagr = (const UINT8 *)&ia32_tlb_fast[0][0].tag[um];
		tagw = (const UINT8 *)&ia32_tlb_fast[0][0].tag[2 | um];
	}
#if FAST_AS == 16
	real = !CPU_STAT_PM;
#endif
	goto locate;

newpage:	/* 今の範囲の外へ飛んだ。クロックは引いてある。cur は飛んだ命令 */
	if (rem <= 0) {
		CPU_PREV_EIP = EIP_OF(cur);
		CPU_EIP = eip;
		FLAGS_EXPORT();
		CPU_REMCLOCK = rem;
		return;
	}
locate:
	if (LIKELY(cpu_codefetch_locate(eip))) {
		start = ia32_codefetch.start;
		winlen = ia32_codefetch.len_b;
		host = ia32_codefetch.host;
	} else if (!fast_rom_locate(eip, &start, &winlen, &host)) {
		goto step_export;
	}
#if FAST_AS == 16
	if (start > 0xffff)
		goto step_export;
	if (winlen > 0x10000 - start)
		winlen = 0x10000 - start;	/* IP は 16 ビットで折り返す */
	if (eip - start >= winlen)
		goto step_export;
#endif
	p = host + (eip - start);
	pend = host + winlen - (FAST_MAXINST - 1);	/* winlen < 15 なら、いつも p >= pend */
	cur = p;
	if ((SINT32)(winlen - (eip - start)) < FAST_MAXINST)
		goto step_export;
	FAST_HOOK();
	op = *p++;
	goto *optbl[op];

	/* 近道が無い所 (VRAM・ウィンドウアクセラレータ・TLB に無いページなど) の MOV。元と同じ関数で読み書きする。
	   例外なら EIP は CPU_PREV_EIP に戻る。mreg = レジスタの番号、msize = 大きさ、mclk = クロック */
memrd:
	MEMCALL_BEGIN();
	switch (msize) {
	case 1:
		FR8(mreg) = cpu_vmemoryread_b(seg, ea);
		break;
	case 2:
		CPU_REGS_WORD(mreg) = cpu_vmemoryread_w(seg, ea);
		break;
	default:
		CPU_REGS_DWORD(mreg) = cpu_vmemoryread_d(seg, ea);
		break;
	}
	goto memend;
memwr:
	MEMCALL_BEGIN();
	switch (msize) {
	case 1:
		cpu_vmemorywrite_b(seg, ea, (UINT8)mreg);
		break;
	case 2:
		cpu_vmemorywrite_w(seg, ea, (UINT16)mreg);
		break;
	default:
		cpu_vmemorywrite_d(seg, ea, mreg);
		break;
	}
memend:
	if (CPU_REMCLOCK <= 0)
		return;
	goto again;

out:		/* クロックを使い切った */
	CPU_PREV_EIP = EIP_OF(cur);
	CPU_EIP = EIP_OF(p);
	FLAGS_EXPORT();
	CPU_REMCLOCK = rem;
	return;

slow:		/* 今の命令を exec_1step に任せる */
	FAST_UNHOOK();
edge:
	eip = EIP_OF(cur);
step_export:
	CPU_EIP = eip;
	FLAGS_EXPORT();
	CPU_REMCLOCK = rem;
step:
	FAST_HOOK();
	exec_1step();
	if (CPU_REMCLOCK <= 0)
		return;
	/* モードが変わっていたら、選び直す */
#if FAST_AS == 32
	if (LIKELY(CPU_STATSAVE.cpu_inst_default.op_32 && CPU_STATSAVE.cpu_inst_default.as_32 && CPU_STAT_SS32 && CPU_STAT_PM))
		goto again;
#else
	if (LIKELY(!CPU_STATSAVE.cpu_inst_default.op_32 && !CPU_STATSAVE.cpu_inst_default.as_32 && !CPU_STAT_SS32))
		goto again;
#endif
	return;

	/* ---- 前置き ---- */
pfx_es:	ovr = CPU_ES_INDEX; goto pfx_seg;
pfx_cs:	ovr = CPU_CS_INDEX; goto pfx_seg;
pfx_ss:	ovr = CPU_SS_INDEX; goto pfx_seg;
pfx_ds:	ovr = CPU_DS_INDEX; goto pfx_seg;
pfx_fs:	ovr = CPU_FS_INDEX; goto pfx_seg;
pfx_gs:	ovr = CPU_GS_INDEX;
pfx_seg:
	op = *p++;
	goto *optbl_s[op];
pfx_os:
	op = *p++;
	goto *optbl_o[op];

	/* ---- 前置きなしのときだけ使う命令 ---- */
#define	JCC(n, c) \
jb##n: \
	if (c) { \
		const UINT32 __d = IMM8S; \
		p++; \
		JMPREL(__d, 7); \
	} \
	p++; \
	NEXT(2);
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
jv##n: \
	if (c) { \
		const UINT32 __d = IMMV(); \
		p += IMMVLEN; \
		JMPREL(__d, 7); \
	} \
	p += IMMVLEN; \
	NEXT(2);
	COND_CASES(JCCV)
#undef	JCCV

jmpb:
	{
		const UINT32 d = IMM8S;
		p++;
		JMPREL(d, 7);
	}
jmpv:
	{
		const UINT32 d = IMMV();
		p += IMMVLEN;
		JMPREL(d, 7);
	}
jcxz:
	{
		const UINT32 d = IMM8S;
		p++;
		if (CXREG == 0)
			JMPREL(d, 8);
		NEXT(4);
	}
loop:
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
call:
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
ret:
	{
		UINT32 ne;
		const UINT8 *ptr;
		RDPTR(ptr, CPU_SS_INDEX, SPREG, RETSIZE);
		ne = RDRET(ptr);
		JMPCHECK(ne);
		SPREG += RETSIZE;
		JMPTO(ne, 11);
	}
retiw:
	{
		UINT32 ne;
		const UINT8 *ptr;
		RDPTR(ptr, CPU_SS_INDEX, SPREG, RETSIZE);
		ne = RDRET(ptr);
		JMPCHECK(ne);
		SPREG += RETSIZE + LOADINTELWORD(p);
		JMPTO(ne, 11);
	}
leave:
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
nop:	/* リアル モード・V86 では、BIOS の呼び出しのことがある */
	if (UNLIKELY(!CPU_STAT_PM || CPU_STAT_VM86))
		goto slow;
	NEXT(0);
cmc:	/* CF だけを変え、OF は変えない */
	fc ^= 0xc0000000;
	NEXT(2);
clc:
	if (F_CF)
		fc ^= 0xc0000000;
	NEXT(2);
stc:
	if (!F_CF)
		fc ^= 0xc0000000;
	NEXT(2);
cld:
	CPU_FLAGH &= ~(D_FLAG >> 8);
	NEXT(2);
std:
	CPU_FLAGH |= (D_FLAG >> 8);
	NEXT(2);

	/* ---- 繰り返しの前置き ---- */
repne:
	goto slow;
repe:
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
				goto slow;
			p++;
		} else if (op == 0xa5 || op == 0xab) {
			size = (FAST_AS == 32) ? 4 : 2;
		} else if (op != 0xa4 && op != 0xaa) {
			goto slow;
		}
		p++;
		if (CPU_FLAGH & (D_FLAG >> 8))
			goto slow;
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
			if (real || fast_seg_ok(sdp, di, n * size, NEED_W))
#else
			if (fast_seg_ok(sdp, di, n * size, NEED_W))
#endif
				dp = fast_ptr(tagw, sdp->u.seg.segbase + di, n * size, CPU_PAGE_WRITE_DATA);
			if (dp == NULL)
				goto rep_one;
			if (op < 0xaa) {
				sdp = &CPU_STAT_SREG(CPU_DS_INDEX);
#if FAST_AS == 16
				if (real || fast_seg_ok(sdp, si, n * size, NEED_R))
#else
				if (fast_seg_ok(sdp, si, n * size, NEED_R))
#endif
					sp = fast_ptr(tagr, sdp->u.seg.segbase + si, n * size, CPU_PAGE_READ_DATA);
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
				CPU_PREV_EIP = EIP_OF(cur);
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
				eip = EIP_OF(p);
				goto newpage;
			}
		} while (rem > 0);
		/* 途中で時間切れ: 次も同じ命令から */
		p = cur;
		goto out;
	}


	/* ---- 前置きなし ---- */
#define	V(n)		n##_n
#define	CALCEA_HOT(m)	CALCEA(m)
#define	OS		FAST_AS
#define	SEG_D		CPU_DS_INDEX
#define	SEG_S		CPU_SS_INDEX
#define	OP2TBL		op2tbl
#include "fastops.mcr"
#undef	V
#undef	CALCEA_HOT
#undef	OS
#undef	SEG_D
#undef	SEG_S
#undef	OP2TBL
	/* ---- 66h ---- */
#define	V(n)		n##_o
#define	CALCEA_HOT(m)	CALCEA_CALL(m)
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
#undef	CALCEA_HOT
#undef	OS
#undef	OS_PREFIX
#undef	SEG_D
#undef	SEG_S
#undef	OP2TBL
	/* ---- セグメントの前置き ---- */
#define	V(n)		n##_s
#define	CALCEA_HOT(m)	CALCEA_CALL(m)
#define	OS		FAST_AS
#define	SEG_D		ovr
#define	SEG_S		ovr
#define	OP2TBL		op2tbl_s
#include "fastops.mcr"
#undef	V
#undef	CALCEA_HOT
#undef	OS
#undef	SEG_D
#undef	SEG_S
#undef	OP2TBL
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
#undef	CALCEA_CALL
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
